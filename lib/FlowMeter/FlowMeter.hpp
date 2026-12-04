#pragma once

typedef struct flowmeter_cfg_t
{
  std::string id;
  uint8_t sensor_pin;
  double calibration_factor;
  double percent_correction_factor;

} flowmeter_cfg_t;

class FlowMeter
{
public:
  FlowMeter(flowmeter_cfg_t _cfg);
  ~FlowMeter();

  std::string id;
  unsigned int total_pulse_count;
  double flow_rate;
  volatile uint32_t raw_edges; // every interrupt; never reset
  double total_liters;
  unsigned long total_milliliters;

  void run();
  void setCalibrationFactor(double factor);
  double getCalibrationFactor() const;

private:
  uint8_t sensor_pin;
  double calibration_factor;
  double percent_correction_factor;
  double frequency;
  volatile int pulse_count;
  unsigned long old_time;

  void IRAM_ATTR pulseCounter();
};
