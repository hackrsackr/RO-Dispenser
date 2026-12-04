#include "Arduino.h"

#include "TDSSensor.hpp"

TDSSensor::TDSSensor(tds_sensor_cfg_t cfg)
{
    id = cfg.id;
    sensor_pin = cfg.sensor_pin;
    tds_factor = cfg.tds_factor;
}

TDSSensor::~TDSSensor()
{
}

void TDSSensor::readTDSSensor()
{
    // Average factory-calibrated millivolt readings. analogRead() counts are
    // not linear on the ESP32, so they can't be turned into volts directly.
    const int N = 30;
    uint32_t sum_mv = 0;
    for (int i = 0; i < N; i++)
    {
        sum_mv += analogReadMilliVolts(sensor_pin);
        delayMicroseconds(200);
    }
    voltage = (sum_mv / (float)N) / 1000.0f; // volts at the pin
    adc = analogRead(sensor_pin);            // raw counts, for diagnostics only

    // Nothing driving the pin: report "no reading", not 0 ppm.
    if (voltage < 0.05f)
    {
        valid = false;
        EC = 0.0f;
        TDS = 0.0f;
        return;
    }

    valid = true;
    // EC polynomial for the module's 0 to 2.3 V output, in uS/cm at 25 C.
    EC = 133.42f * voltage * voltage * voltage
       - 255.86f * voltage * voltage
       + 857.39f * voltage;
    if (EC < 0.0f) EC = 0.0f;
    TDS = EC * tds_factor;
}
