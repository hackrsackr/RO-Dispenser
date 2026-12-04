/*
  Rui Santos & Sara Santos - Random Nerd Tutorials
  https://RandomNerdTutorials.com/esp32-web-server-beginners-guide/
  Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files.
  The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
*/

#include "Arduino.h"
#include "ArduinoJson.h"
#include <WiFi.h>
#include <WebServer.h>
#include <EspMQTTClient.h>

#include <vector>

#include <FlowMeter.hpp>
#include <flow_config.h>
#include "settings.h"

std::vector<FlowMeter *> _FLOWMETERS;
std::vector<TDSSensor *> _TDSSENSORS;

// Assign output variables to GPIO pins
const int RELAY_PIN_1 = 16;
const int LED_PIN = 23;

String relay_state = "off";
String ready_state = "Ready";
String flow_state = "0";

#ifndef TARGET_PULSES
#define TARGET_PULSES 6600 // fallback if an environment doesn't set it
#endif
int target_pulses = TARGET_PULSES; // still changeable at runtime via /config

// Fill safety limits (tune after a bench test)
constexpr uint32_t MAX_FILL_MS = 5UL * 60UL * 1000UL; // hard cap per fill
constexpr uint32_t STALL_TIMEOUT_MS = 10UL * 1000UL;  // stop if no pulses this long

String fill_fault = "";  // why the last fill stopped, if not the target
uint32_t fill_started_at = 0;
uint32_t last_pulse_at = 0;
uint32_t last_pulse_count = 0;

// Shared look for every page
const char *PAGE_STYLE = R"CSS(
:root {
  --bg: #f4f6f8; --card: #ffffff; --text: #1d2630; --muted: #5f6b76;
  --go: #2e7d32; --stop: #c62828; --accent: #1565c0;
}
@media (prefers-color-scheme: dark) {
  :root { --bg: #121417; --card: #1e2328; --text: #e8edf2; --muted: #9aa4af; }
}
* { box-sizing: border-box; }
body { margin: 0; font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
       background: var(--bg); color: var(--text); }
header { padding: 16px; text-align: center; }
h1 { margin: 0; font-size: 1.6rem; }
main { max-width: 720px; margin: 0 auto; padding: 0 16px 24px; }
h2 { font-size: 1.1rem; margin: 24px 0 8px; color: var(--muted); }
.grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(180px, 1fr)); gap: 12px; }
.card { background: var(--card); border-radius: 12px; padding: 16px;
        box-shadow: 0 1px 3px rgba(0, 0, 0, .12); margin-bottom: 12px; }
.label { font-size: .8rem; color: var(--muted); text-transform: uppercase; letter-spacing: .05em; }
.value { font-size: 2rem; font-weight: 700; font-variant-numeric: tabular-nums; }
.badge { display: inline-block; padding: 4px 12px; border-radius: 999px; font-weight: 600;
         color: #fff; background: var(--muted); }
.badge.on { background: var(--stop); }
.badge.off { background: var(--go); }
.fault { background: #fff3e0; color: #7a4100; border-radius: 8px; padding: 10px; margin: 12px 0; }
.btn { display: block; width: 100%; padding: 20px; font-size: 1.4rem; font-weight: 700;
       border: 0; border-radius: 12px; color: #fff; background: var(--go); cursor: pointer; }
.btn.stop { background: var(--stop); }
.btn.secondary { background: var(--accent); }
input { font-size: 1.2rem; padding: 10px; border-radius: 8px; width: 100%;
        border: 1px solid var(--muted); background: var(--card); color: var(--text); }
a { color: var(--accent); font-size: 1.1rem; }
)CSS";

String pageStart(const String &title)
{
  String s = "<!DOCTYPE html><html><head>"
             "<meta charset=\"utf-8\">"
             "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
             "<link rel=\"icon\" href=\"data:,\">"
             "<title>" + title + "</title><style>";
  s += PAGE_STYLE;
  s += "</style></head><body><header><h1>" + title + "</h1></header><main>";
  return s;
}

String pageEnd()
{
  return "</main></body></html>";
}

// Create a web server object
WebServer server(80);
EspMQTTClient *client = nullptr; // created in setup() once settings are loaded

void onConnectionEstablished();
void handleRoot();
void handleData();
void handleConfig();
void handleSetTarget();

// Admin token check for every route that changes state. Sends the error
// response itself and returns false, so the caller must return right away.
bool requireToken()
{
  if (g_admin_token.length() == 0)
  {
    server.send(503, "text/plain", "Admin token not set. Send 'token <value>' over USB serial.");
    return false;
  }
  if (!server.hasArg("token") || server.arg("token") != g_admin_token)
  {
    server.send(401, "text/plain", "Wrong or missing token. Go back and try again.");
    return false;
  }
  return true;
}

// Turn the fill relay on. No HTTP here, so it is safe to call from loop().
void setRelayOn()
{
  FlowMeter *f = _FLOWMETERS.empty() ? nullptr : _FLOWMETERS[0];
  last_pulse_count = f ? static_cast<uint32_t>(f->total_pulse_count) : 0;
  fill_started_at = millis();
  last_pulse_at = fill_started_at;
  fill_fault = "";

  relay_state = "on";
  digitalWrite(RELAY_PIN_1, HIGH);
}

// Turn the fill relay off. No HTTP here, so it is safe to call from loop().
void setRelayOff()
{
  relay_state = "off";
  digitalWrite(RELAY_PIN_1, LOW);
  ready_state = "Not Ready";
}

// Route handlers: change state, then redirect to "/" so the address bar never
// keeps /Relay/on or /Relay/off. A browser reload then re-fetches "/" and cannot
// start another fill.
void activateRelay1()
{
  if (!requireToken()) return;
  setRelayOn();
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

void deactivateRelay1()
{
  if (!requireToken()) return;
  setRelayOff();
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

// Function to handle turning GPIO 27 on
void lockDispenser()
{
  if (!requireToken()) return;
  ready_state = "Not Ready";
  handleRoot();
}

// Function to handle turning GPIO 27 off
void resetDispenser()
{
  if (!requireToken()) return;
  ready_state = "Ready";
  handleRoot();
}

void handleSetTarget()
{
  if (!requireToken()) return;
  if (server.hasArg("target_pulses"))
  {
    int requested = server.arg("target_pulses").toInt();
    if (requested > 0)
    {
      target_pulses = requested;
    }
  }

  // Post/redirect/get: send the browser back to the config page
  server.sendHeader("Location", "/config");
  server.send(303, "text/plain", "");
}

// Function to handle the root URL and show the current states
void handleRoot()
{
  String html = pageStart("RO Dispenser");

  // Relay status and control
  html += "<div class=\"card\"><div class=\"label\">Relay</div>";
  html += (relay_state == "on") ? "<span class=\"badge on\">FILLING</span>"
                                : "<span class=\"badge off\">IDLE</span>";
  if (fill_fault.length() > 0)
  {
    html += "<div class=\"fault\">Last fill stopped: " + fill_fault + "</div>";
  }
  if (relay_state == "off")
  {
    html += "<form method=\"POST\" action=\"/Relay/on\" "
            "onsubmit=\"return confirm('Start a fill?');\">"
            "<input type=\"password\" name=\"token\" placeholder=\"admin token\" required>"
            "<button class=\"btn\" type=\"submit\">DO IT LADY!</button></form>";
  }
  else
  {
    html += "<form method=\"POST\" action=\"/Relay/off\">"
            "<input type=\"password\" name=\"token\" placeholder=\"admin token\" required>"
            "<button class=\"btn stop\" type=\"submit\">STOP</button></form>";
  }
  html += "</div>";

  // Live readings, filled in by /data every second
  html += R"HTML(
<h2>This fill</h2>
<div class="grid">
  <div class="card"><div class="label">Pulses</div><div class="value" id="pulses">--</div>
    <div class="label">target <span id="target">--</span></div></div>
  <div class="card"><div class="label">Dispensed</div><div class="value"><span id="ml">--</span> mL</div></div>
  <div class="card"><div class="label">Flow</div><div class="value"><span id="lpm">--</span></div>
    <div class="label">L/min</div></div>
</div>
<h2>TDS</h2>
<div class="grid" id="tds"><p class="label">waiting for sensors...</p></div>
<p class="label" id="status"></p>
<p><a href="/config">Config</a></p>
<script>
function poll() {
  fetch('/data', { cache: 'no-store' })
    .then(function (r) { return r.json(); })
    .then(function (d) {
      document.getElementById('pulses').textContent = d.pulses;
      document.getElementById('target').textContent = d.target;
      document.getElementById('ml').textContent = d.ml;
      document.getElementById('lpm').textContent = Number(d.lpm).toFixed(2);
      var html = '';
      d.tds.forEach(function (t) {
        html += '<div class="card"><div class="label">' + t.id + '</div>'
              + '<div class="value">' + Number(t.tds).toFixed(0) + ' ppm</div>'
              + '<div class="label">EC ' + Number(t.ec).toFixed(0) + ' | '
              + Number(t.voltage).toFixed(3) + ' V</div></div>';
      });
      document.getElementById('tds').innerHTML = html;
      document.getElementById('status').textContent = 'updated ' + new Date().toLocaleTimeString();
    })
    .catch(function () {
      document.getElementById('status').textContent = 'lost connection to dispenser';
    });
}
poll();
setInterval(poll, 1000);
</script>
)HTML";

  html += pageEnd();
  server.send(200, "text/html", html);
}

// JSON snapshot of the current readings, polled by the status page
void handleData()
{
  DynamicJsonDocument doc(1024);
  doc["relay"] = relay_state;
  doc["target"] = target_pulses;

  if (!_FLOWMETERS.empty())
  {
    FlowMeter *f = _FLOWMETERS[0];
    doc["pulses"] = f->total_pulse_count;
    doc["raw_edges"] = f->raw_edges;
    doc["ml"] = f->total_milliliters;
    doc["lpm"] = f->flow_rate;
  }

  JsonArray tds = doc.createNestedArray("tds");
  for (auto *t : _TDSSENSORS)
  {
    JsonObject o = tds.createNestedObject();
    o["id"] = t->id.c_str();
    o["tds"] = t->TDS;
    o["valid"] = t->valid;
    o["ec"] = t->EC;
    o["voltage"] = t->voltage;
    o["adc"] = t->adc;
  }

  String out;
  serializeJson(doc, out);
  server.sendHeader("Cache-Control", "no-cache");
  server.send(200, "application/json", out);
}

// Config page: settings that used to live on the home page
void handleConfig()
{
  String html = pageStart("RO Dispenser Config");
  html += "<form method=\"POST\" action=\"/settarget\">"
          "<input type=\"password\" name=\"token\" placeholder=\"admin token\" required>";
  html += "<div class=\"card\"><label class=\"label\">Target pulses</label>";
  html += "<input type=\"number\" name=\"target_pulses\" value=\"" + String(target_pulses) + "\" min=\"1\" step=\"1\">";
  html += "</div><p><button class=\"btn secondary\" type=\"submit\">Update</button></p></form>";
  html += "<p><a href=\"/\">Back to dashboard</a></p>";
  html += pageEnd();
  server.send(200, "text/html", html);
}

// ---- Serial provisioning (USB only; credentials never go over the network) ----
void printSettings()
{
  Serial.printf("wifi ssid set:       %s\n", g_ssid.length() ? "yes" : "no");
  Serial.printf("mqtt host:           %s\n", g_mqtt_host.length() ? g_mqtt_host.c_str() : _MQTTHOST);
  Serial.printf("mqtt port:           %u\n", g_mqtt_port ? (unsigned)g_mqtt_port : (unsigned)_MQTTPORT);
  Serial.printf("admin token set:     %s\n", g_admin_token.length() ? "yes" : "no");
  Serial.printf("flow calibration:    %s\n", g_flow_cal > 0.0 ? "saved on device" : "build default");
  Serial.printf("stall timeout:       %lu s (0 = off)\n", (unsigned long)(g_stall_ms / 1000UL));
}

void printSerialHelp()
{
  Serial.println("commands:");
  Serial.println("  show                      current settings (no passwords)");
  Serial.println("  wifi <ssid> <password>    save Wi-Fi and reboot (ssid cannot contain spaces)");
  Serial.println("  mqtt <host> <port>        save MQTT broker and reboot");
  Serial.println("  token <value>             set admin token for /cal/ endpoints (8+ characters)");
  Serial.println("  stall <seconds>           no-flow shutoff; 0 turns it off (max fill time stays on)");
  Serial.println("  reboot");
}

void handleSerialLine(String line)
{
  line.trim();
  if (line.length() == 0) return;

  if (line == "help")
  {
    printSerialHelp();
  }
  else if (line == "show")
  {
    printSettings();
  }
  else if (line.startsWith("wifi "))
  {
    String rest = line.substring(5);
    int sp = rest.indexOf(' ');
    if (sp <= 0)
    {
      Serial.println("usage: wifi <ssid> <password>");
      return;
    }
    settingsSaveWifi(rest.substring(0, sp), rest.substring(sp + 1));
    Serial.println("Wi-Fi saved. Rebooting to apply.");
    delay(500);
    ESP.restart();
  }
  else if (line.startsWith("mqtt "))
  {
    String rest = line.substring(5);
    int sp = rest.indexOf(' ');
    if (sp <= 0)
    {
      Serial.println("usage: mqtt <host> <port>");
      return;
    }
    settingsSaveMqtt(rest.substring(0, sp), (uint16_t)rest.substring(sp + 1).toInt());
    Serial.println("MQTT saved. Rebooting to apply.");
    delay(500);
    ESP.restart();
  }
  else if (line.startsWith("token "))
  {
    String t = line.substring(6);
    t.trim();
    if (t.length() < 8)
    {
      Serial.println("token must be at least 8 characters.");
      return;
    }
    settingsSaveToken(t);
    Serial.println("admin token saved.");
  }
  else if (line.startsWith("stall "))
  {
    uint32_t seconds = (uint32_t)line.substring(6).toInt();
    settingsSaveStall(seconds * 1000UL);
    Serial.printf("stall timeout set to %lu s (0 = off)\n", (unsigned long)seconds);
  }
  else if (line == "reboot")
  {
    ESP.restart();
  }
  else
  {
    Serial.println("unknown command. send 'help'.");
  }
}

// ---- Remote calibration (token required; never touches the relay) ----
// Flow: POST /cal/start, run water with the normal DO IT LADY button, POST /cal/stop,
// POST /cal/liters with the measured volume, then POST /cal/apply with the new factor.

struct CalRun
{
  bool running = false;
  bool ready = false;
  uint32_t start_pulses = 0;
  uint32_t start_ms = 0;
  uint32_t pulses = 0;
  double seconds = 0.0;
};
CalRun cal_run;

FlowMeter *flowMeter()
{
  return _FLOWMETERS.empty() ? nullptr : _FLOWMETERS[0];
}

void handleCalStart()
{
  if (!requireToken()) return;
  FlowMeter *f = flowMeter();
  if (!f)
  {
    server.send(500, "application/json", "{\"error\":\"no flow meter\"}");
    return;
  }
  cal_run.start_pulses = f->total_pulse_count;
  cal_run.start_ms = millis();
  cal_run.running = true;
  cal_run.ready = false;
  server.send(200, "application/json", "{\"status\":\"running\"}");
}

void handleCalStop()
{
  if (!requireToken()) return;
  if (!cal_run.running)
  {
    server.send(409, "application/json", "{\"error\":\"no run in progress; POST /cal/start first\"}");
    return;
  }
  FlowMeter *f = flowMeter();
  uint32_t now_pulses = f ? f->total_pulse_count : 0;
  cal_run.running = false;

  // The counter drops back to 0 when a fill reaches its target. If it went
  // below the start value, this run can't be trusted.
  if (now_pulses < cal_run.start_pulses)
  {
    cal_run.ready = false;
    server.send(409, "application/json",
                "{\"error\":\"pulse counter reset during the run (target reached). Raise the target and stop with STOP.\"}");
    return;
  }

  cal_run.pulses = now_pulses - cal_run.start_pulses;
  cal_run.seconds = (millis() - cal_run.start_ms) / 1000.0;
  cal_run.ready = true;

  char buf[120];
  snprintf(buf, sizeof(buf), "{\"pulses\":%lu,\"seconds\":%.1f}",
           (unsigned long)cal_run.pulses, cal_run.seconds);
  server.send(200, "application/json", buf);
}

void handleCalLiters()
{
  if (!requireToken()) return;
  if (!cal_run.ready || cal_run.seconds <= 0.0)
  {
    server.send(409, "application/json", "{\"error\":\"no completed run; POST /cal/stop first\"}");
    return;
  }
  double liters = server.arg("value").toDouble();
  if (liters <= 0.0)
  {
    server.send(400, "application/json", "{\"error\":\"value must be liters greater than 0\"}");
    return;
  }

  FlowMeter *f = flowMeter();
  double current = f ? f->getCalibrationFactor() : 0.0;
  double ppl = cal_run.pulses / liters;
  double suggested = ppl / 60.0;                       // firmware: pulses per liter = cal * 60
  double fw_liters = cal_run.pulses / (current * 60.0);
  double err_pct = (fw_liters - liters) / liters * 100.0;
  double lpm = liters / (cal_run.seconds / 60.0);

  char buf[320];
  snprintf(buf, sizeof(buf),
           "{\"liters\":%.3f,\"avg_lpm\":%.2f,\"pulses_per_liter\":%.1f,\"suggested_cal\":%.2f,"
           "\"current_cal\":%.2f,\"firmware_liters\":%.3f,\"error_pct\":%.2f}",
           liters, lpm, ppl, suggested, current, fw_liters, err_pct);
  server.send(200, "application/json", buf);
}

void handleCalApply()
{
  if (!requireToken()) return;
  double new_cal = server.arg("value").toDouble();
  FlowMeter *f = flowMeter();
  if (new_cal <= 0.0 || !f)
  {
    server.send(400, "application/json", "{\"error\":\"value must be a calibration factor greater than 0\"}");
    return;
  }
  f->setCalibrationFactor(new_cal);  // takes effect immediately, no reflash
  settingsSaveFlowCal(new_cal);      // survives reboot
  char buf[80];
  snprintf(buf, sizeof(buf), "{\"calibration\":%.2f,\"saved\":true}", new_cal);
  server.send(200, "application/json", buf);
}

void handleCalVoltage()
{
  if (!requireToken()) return;
  static const uint8_t TDS_ADC_PINS[] = {34, 35}; // matches TDS_CFGS in flow_config.h
  String out = "{";
  for (size_t i = 0; i < 2; i++)
  {
    uint32_t sum = 0;
    for (int s = 0; s < 32; s++)
    {
      sum += analogReadMilliVolts(TDS_ADC_PINS[i]);
      delayMicroseconds(200);
    }
    char buf[48];
    snprintf(buf, sizeof(buf), "%s\"pin%u_mv\":%.1f", i ? "," : "",
             (unsigned)TDS_ADC_PINS[i], sum / 32.0);
    out += buf;
  }
  out += "}";
  server.send(200, "application/json", out);
}

// Set the no-flow timeout remotely. 0 turns the check off; max fill time stays on.
void handleCalStall()
{
  if (!requireToken()) return;
  uint32_t seconds = (uint32_t)server.arg("seconds").toInt();
  settingsSaveStall(seconds * 1000UL);
  char buf[80];
  snprintf(buf, sizeof(buf), "{\"stall_s\":%lu}", (unsigned long)seconds);
  server.send(200, "application/json", buf);
}

void setup()
{
  // Force the relay OFF before anything else runs: serial, Wi-Fi, MQTT,
  // and sensor setup all come after this.
  pinMode(RELAY_PIN_1, OUTPUT);
  digitalWrite(RELAY_PIN_1, LOW);

  Serial.begin(115200);

  settingsLoad();
  // client.enableDebuggingMessages();

  for (auto &cfg : FLOW_CFGS)
  {
    FlowMeter *f = new FlowMeter(cfg);
    _FLOWMETERS.push_back(f);
  }

  if (g_flow_cal > 0.0 && !_FLOWMETERS.empty())
  {
    _FLOWMETERS[0]->setCalibrationFactor(g_flow_cal);
  }

  for (auto &cfg : TDS_CFGS)
  {
    TDSSensor *t = new TDSSensor(cfg);
    _TDSSENSORS.push_back(t);
  }

  // Initialize the output variables as outputs
  pinMode(RELAY_PIN_1, OUTPUT);
  pinMode(LED_PIN, OUTPUT);

  // Set outputs to LOW
  digitalWrite(RELAY_PIN_1, LOW);
  digitalWrite(LED_PIN, LOW);

  // Connect to Wi-Fi. Credentials come from flash (set with the serial 'wifi' command).
  // The wait is bounded so the serial console keeps working when Wi-Fi is down.
  if (g_ssid.length() == 0)
  {
    WiFi.mode(WIFI_STA);
    Serial.println("Not provisioned. Send 'wifi <ssid> <password>' over serial.");
  }
  else
  {
    client = new EspMQTTClient(g_ssid.c_str(), g_pass.c_str(),
                               g_mqtt_host.length() ? g_mqtt_host.c_str() : _MQTTHOST,
                               "", "", _CLIENTID,
                               g_mqtt_port ? g_mqtt_port : _MQTTPORT);
    client->enableOTA();

    Serial.print("Connecting to ");
    Serial.println(g_ssid);
    WiFi.begin(g_ssid.c_str(), g_pass.c_str());
    uint32_t started = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - started < 15000)
    {
      delay(500);
      Serial.print(".");
    }
    Serial.println("");
    if (WiFi.status() == WL_CONNECTED)
    {
      Serial.println("WiFi connected.");
      Serial.println(WiFi.localIP());
    }
    else
    {
      Serial.println("WiFi not connected yet; EspMQTTClient keeps retrying.");
    }
  }

  // Set up the web server to handle different routes
  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/config", handleConfig);
  server.on("/settarget", HTTP_POST, handleSetTarget);
  server.on("/Relay/on", HTTP_POST, activateRelay1);
  server.on("/Relay/off", HTTP_POST, deactivateRelay1);
  server.on("/Ready", lockDispenser);
  server.on("/Not Ready", resetDispenser);
  server.on("/cal/start", HTTP_POST, handleCalStart);
  server.on("/cal/stop", HTTP_POST, handleCalStop);
  server.on("/cal/liters", HTTP_POST, handleCalLiters);
  server.on("/cal/apply", HTTP_POST, handleCalApply);
  server.on("/cal/voltage", HTTP_GET, handleCalVoltage);
  server.on("/cal/stall", HTTP_POST, handleCalStall);
  // Start the web server
  server.begin();
  Serial.println("HTTP server started");
}

void loop()
{
  // Handle incoming client requests
  server.handleClient();
  if (client) client->loop();

  if (Serial.available())
  {
    handleSerialLine(Serial.readStringUntil('\n'));
  }

  DynamicJsonDocument message(1024);
  message["key"] = _CLIENTID;

  for (auto &flowmeter : _FLOWMETERS)
  {
    flowmeter->run();

    if (flowmeter->total_pulse_count >= target_pulses)
    {
      setRelayOff();
      flowmeter->total_pulse_count = 0;
    }

    flow_state = String(flowmeter->total_milliliters);
  }

  // Fill safety: stop on stall or on exceeding the max fill time
  if (relay_state == "on")
  {
    uint32_t now = millis();

    if (!_FLOWMETERS.empty())
    {
      uint32_t pulses = static_cast<uint32_t>(_FLOWMETERS[0]->total_pulse_count);
      if (pulses != last_pulse_count)
      {
        last_pulse_count = pulses;
        last_pulse_at = now;
      }
    }

    if (g_stall_ms > 0 && now - last_pulse_at > g_stall_ms)
    {
      fill_fault = "no flow (stalled)";
      setRelayOff();
    }
    else if (now - fill_started_at > MAX_FILL_MS)
    {
      fill_fault = "max fill time reached";
      setRelayOff();
    }
  }

  for (auto &tdssensor : _TDSSENSORS)
  {
    tdssensor->readTDSSensor();
    // MQTT carries only the RO sensor's ppm. The dashboard /data page still has all fields.
    if (tdssensor->id == "RO_Water_TDS")
    {
      if (tdssensor->valid)
        message["data"]["RO_Water_TDS"]["ppm"] = tdssensor->TDS;
      else
        message["data"]["RO_Water_TDS"]["ppm"] = nullptr;
    }
  }

  // One status line per second on USB serial. MQTT is unchanged.
  static uint32_t lastStatus = 0;
  if (millis() - lastStatus >= 1000)
  {
    lastStatus = millis();
    FlowMeter *f = flowMeter();
    Serial.printf("t=%lus relay=%s pulses=%lu ml=%lu lpm=%.2f target=%d raw=%lu",
                  (unsigned long)(millis() / 1000),
                  relay_state.c_str(),
                  f ? (unsigned long)f->total_pulse_count : 0UL,
                  f ? (unsigned long)f->total_milliliters : 0UL,
                  f ? f->flow_rate : 0.0,
                  target_pulses,
                  f ? (unsigned long)f->raw_edges : 0UL);
    for (auto &t : _TDSSENSORS)
    {
      Serial.printf(" %s=%.0fppm", t->id.c_str(), t->TDS);
    }
    Serial.println();
  }

  // message["data"]["memory"]["Output_memory_size"] = message.memoryUsage();

  serializeJsonPretty(message["data"], Serial);
  // serializeJson(message["data"], Serial);
  Serial.println("");

  static uint32_t lastPublish = 0;
  if (millis() - lastPublish >= _PUBLISH_INTERVAL_MS)
  {
    lastPublish = millis();
    String payload;
    serializeJson(message, payload);
    if (client) client->publish(_PUBTOPIC, payload); // returns false if MQTT is down; retried next interval
  }

  delay(1000);
}

// This function is called once everything is connected (Wifi and MQTT)
// WARNING : YOU MUST IMPLEMENT IT IF YOU USE EspMQTTClient
void onConnectionEstablished()
{
}