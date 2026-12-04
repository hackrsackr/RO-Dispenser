#include <Arduino.h>
#include <FunctionalInterrupt.h>
#include "FlowMeter.hpp"

const unsigned long MIN_INTERVAL = 1000000UL; // Minimum interval between flow events (in microseconds)

FlowMeter::FlowMeter(flowmeter_cfg_t cfg)
{
    id = cfg.id;
    sensor_pin = cfg.sensor_pin;
    calibration_factor = cfg.calibration_factor;
    percent_correction_factor = cfg.percent_correction_factor;

    pulse_count = 0;
    raw_edges = 0;
    frequency = 0.0;
    flow_rate = 0.0;
    total_liters = 0.0;
    total_pulse_count = 0;
    total_milliliters = 0;
    old_time = micros();

    pinMode(sensor_pin, INPUT_PULLUP);
    // Attached once for the life of the object. run() never detaches it, so
    // pulses that arrive while run() is working are not lost.
    attachInterrupt(digitalPinToInterrupt(sensor_pin), std::bind(&FlowMeter::pulseCounter, this), RISING);
}

FlowMeter::~FlowMeter()
{
    detachInterrupt(sensor_pin);
}

void FlowMeter::run()
{
    unsigned long now = micros();
    unsigned long elapsed = now - old_time;
    if (elapsed <= MIN_INTERVAL)
    {
        return;
    }

    // Take the pulses counted so far and reset the counter. The critical
    // section is only long enough to copy and clear one integer.
    noInterrupts();
    unsigned int pulses = pulse_count;
    pulse_count = 0;
    interrupts();

    old_time = now;
    frequency = (double)pulses * 1000000.0 / (double)elapsed; // Hz
    flow_rate = (frequency / calibration_factor) * percent_correction_factor;
    total_pulse_count += pulses;
    total_liters = total_pulse_count / (calibration_factor * 60.0); // seconds to minutes
    total_milliliters = (unsigned long)(total_liters * 1000.0);
}

void IRAM_ATTR FlowMeter::pulseCounter()
{
    pulse_count++;
    raw_edges++;
}

void FlowMeter::setCalibrationFactor(double factor)
{
    calibration_factor = factor;
}

double FlowMeter::getCalibrationFactor() const
{
    return calibration_factor;
}
