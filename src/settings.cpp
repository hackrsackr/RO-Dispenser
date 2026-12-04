#include "settings.h"
#include <Preferences.h>

String g_ssid;
String g_pass;
String g_mqtt_host;
uint16_t g_mqtt_port = 0;
String g_admin_token;
double g_flow_cal = 0.0;
uint32_t g_stall_ms = 10000;

static const char *NS = "dispenser";

void settingsLoad()
{
  Preferences p;
  p.begin(NS, true); // read-only
  g_ssid = p.getString("ssid", "");
  g_pass = p.getString("pass", "");
  g_mqtt_host = p.getString("mqtt_host", "");
  g_mqtt_port = p.getUShort("mqtt_port", 0);
  g_admin_token = p.getString("token", "");
  g_flow_cal = p.getDouble("flow_cal", 0.0);
  g_stall_ms = p.getUInt("stall_ms", 10000);
  p.end();
}

void settingsSaveWifi(const String &ssid, const String &pass)
{
  Preferences p;
  p.begin(NS, false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
  g_ssid = ssid;
  g_pass = pass;
}

void settingsSaveMqtt(const String &host, uint16_t port)
{
  Preferences p;
  p.begin(NS, false);
  p.putString("mqtt_host", host);
  p.putUShort("mqtt_port", port);
  p.end();
  g_mqtt_host = host;
  g_mqtt_port = port;
}

void settingsSaveToken(const String &token)
{
  Preferences p;
  p.begin(NS, false);
  p.putString("token", token);
  p.end();
  g_admin_token = token;
}

void settingsSaveFlowCal(double cal)
{
  Preferences p;
  p.begin(NS, false);
  p.putDouble("flow_cal", cal);
  p.end();
  g_flow_cal = cal;
}

void settingsSaveStall(uint32_t ms)
{
  Preferences p;
  p.begin(NS, false);
  p.putUInt("stall_ms", ms);
  p.end();
  g_stall_ms = ms;
}
