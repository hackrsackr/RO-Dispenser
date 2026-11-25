// Calibration test for the dispenser: checks TDS voltages and flow calibration.
// Does NOT control the relay. Read-only on the TDS pins, and counts pulses on
// the flow pin. Safe to run with the unit installed.
//
// Serial commands (115200 baud, newline-terminated):
//   v            read TDS pin voltages (compare to a multimeter at each pin, to GND)
//   s            start a flow run (reset pulse counter and timer)
//   e            stop the flow run and show pulses and elapsed time
//   L <liters>   enter the measured liters for the last run (from a bucket or scale)
//   h            help

#include <Arduino.h>

#ifndef FLOW_PIN
#define FLOW_PIN 13
#endif
#ifndef FLOW_CAL
#define FLOW_CAL 27.50  // firmware calibration: pulses per (L/min)
#endif

static const uint8_t TDS_PINS[] = {34, 35};
static const size_t NUM_TDS = sizeof(TDS_PINS) / sizeof(TDS_PINS[0]);

static volatile uint32_t pulses = 0;
static bool running = false;
static uint32_t run_start_us = 0;
static uint32_t run_pulses = 0;
static double run_seconds = 0.0;
static bool have_run = false;

void IRAM_ATTR onPulse()
{
  if (running) pulses++;
}

void printHelp()
{
  Serial.println("commands: v | s | e | L <liters> | h");
}

// Average N samples of raw ADC and millivolts for one pin.
void reportVoltage(uint8_t pin)
{
  const int N = 64;
  uint32_t raw_sum = 0;
  uint32_t mv_sum = 0;
  for (int i = 0; i < N; i++)
  {
    raw_sum += analogRead(pin);
    mv_sum += analogReadMilliVolts(pin);
    delayMicroseconds(200);
  }
  double raw = raw_sum / (double)N;
  double mv = mv_sum / (double)N / 1000.0;

  // Two conversions the firmware could use. The current code uses 5.0 V
  // (before Phase 0) or 3.3 V (after). The calibrated core value is in "core".
  double v_33 = raw * 3.3 / 4096.0;
  double v_50 = raw * 5.0 / 4096.0;

  Serial.printf("pin %2u  raw %7.1f  core_V %6.3f  calc@3.3V %6.3f  calc@5.0V %6.3f\n",
                (unsigned)pin, raw, mv, v_33, v_50);
}

void reportVoltages()
{
  Serial.println("TDS voltage check (compare core_V to a multimeter at each pin):");
  for (size_t i = 0; i < NUM_TDS; i++)
  {
    reportVoltage(TDS_PINS[i]);
  }
  Serial.println("Use the core_V column as the reference. calc@3.3V is correct only if it matches core_V.");
}

void startRun()
{
  noInterrupts();
  pulses = 0;
  interrupts();
  run_start_us = micros();
  running = true;
  have_run = false;
  Serial.println("flow run started. Run water now, then send 'e'.");
}

void endRun()
{
  if (!running)
  {
    Serial.println("no run in progress. send 's' first.");
    return;
  }
  running = false;
  noInterrupts();
  run_pulses = pulses;
  interrupts();
  run_seconds = (micros() - run_start_us) / 1000000.0;
  have_run = true;
  Serial.printf("run stopped: %lu pulses in %.1f s (%.2f pulses/s)\n",
                (unsigned long)run_pulses, run_seconds, run_pulses / run_seconds);
  Serial.println("now send 'L <liters>' with the measured volume.");
}

void reportCalibration(double measured_liters)
{
  if (measured_liters <= 0.0)
  {
    Serial.println("liters must be greater than 0.");
    return;
  }

  double pulses_per_liter = run_pulses / measured_liters;
  double measured_cal = pulses_per_liter / 60.0;  // firmware uses pulses/liter = cal * 60
  double fw_liters = run_pulses / (FLOW_CAL * 60.0);
  double error_pct = (fw_liters - measured_liters) / measured_liters * 100.0;
  double measured_lpm = measured_liters / (run_seconds / 60.0);

  Serial.println("---- flow calibration result ----");
  Serial.printf("measured volume:          %.3f L\n", measured_liters);
  Serial.printf("average flow:             %.2f L/min\n", measured_lpm);
  Serial.printf("pulses per liter:         %.1f\n", pulses_per_liter);
  Serial.printf("calibration factor now:   %.2f (firmware reads %.3f L)\n", (double)FLOW_CAL, fw_liters);
  Serial.printf("suggested calibration:    %.2f\n", measured_cal);
  Serial.printf("firmware error:           %+.2f %%\n", error_pct);
  Serial.println("Repeat at least 3 runs of 1 L or more and average the suggested values.");
}

void handleLine(String line)
{
  line.trim();
  if (line.length() == 0) return;

  char cmd = line.charAt(0);
  if (cmd == 'v') reportVoltages();
  else if (cmd == 's') startRun();
  else if (cmd == 'e') endRun();
  else if (cmd == 'L')
  {
    if (!have_run)
    {
      Serial.println("no completed run. send 's' then 'e' first.");
      return;
    }
    reportCalibration(line.substring(1).toDouble());
  }
  else if (cmd == 'h') printHelp();
  else Serial.println("unknown command. send 'h' for help.");
}

void setup()
{
  Serial.begin(115200);
  delay(500);
  analogReadResolution(12);
  pinMode(FLOW_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(FLOW_PIN), onPulse, RISING);
  Serial.printf("calibration test ready. flow pin %d, firmware cal %.2f\n", FLOW_PIN, (double)FLOW_CAL);
  printHelp();
}

void loop()
{
  if (Serial.available())
  {
    handleLine(Serial.readStringUntil('\n'));
  }
}
