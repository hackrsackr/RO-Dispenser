#pragma once

#include "FlowMeter.hpp"
#include "TDSSensor.hpp"
#include "secrets.h"

#include <vector>

constexpr auto _SSID = SECRET_SSID;
constexpr auto _PASS = SECRET_PASS;

constexpr bool _PUBLISHMQTT = true;
constexpr auto _MQTTHOST = "10.0.0.115";
constexpr auto _MQTTPORT = 1883;
// Unit identity: set per environment in platformio.ini (-DUNIT_ID="...")
#ifndef UNIT_ID
#define UNIT_ID "unit"
#endif
constexpr auto _CLIENTID = UNIT_ID;
constexpr auto _PUBTOPIC = "brewcast/history/" UNIT_ID;
constexpr uint32_t _PUBLISH_INTERVAL_MS = 5000; // matches spark-two's 5 s cadence

// Calibration factors
/*
    FLOW_CHARACTERISTICS_CODE: YF-S302
    1311 pulses = liter

    f(hz) = Q(L/s) * 1311
    f(hz) = [Q(L/m) * 1311] / 60 -> f(hz) = Q(L/m) * 21.85
    f(hz) = [Q(L/h) * 1311] / 60 / 60 -> f(hz) = Q(L/h) * 0.3642

    Q(L/s) = f(hz) / 1311
    Q(L/m) = [f(hz) / 1311] / 60 -> Q(L/m) = f(hz) / 21.85
    Q(L/h) = [f(hz) / 1311] / 60 / 60 -> Q(L/h) = f(hz) / 0.3642
*/
constexpr auto _YF_S302 = 21.85; // Q(L/m)

/*
    FLOW_CHARACTERISTICS_CODE: YF-S402-B
    1920 pulses = 1 liter

    f(hz) = Q(L/s) * 1920
    f(hz) = [Q(L/m) * 1920] / 60 -> f(hz) = Q(L/m) * 32
    f(hz) = [Q(L/h) * 1920] / 60 / 60 -> f(hz) = Q(L/h) * 0.5333

    Q(L/s) = f(hz) / 1920
    Q(L/m) = [f(hz) / 1920] * 60 -> Q(L/m) = f(hz) / 32
    Q(L/h) = [f(hz) / 1920] * 60 * 60 -> Q(L/h) = f(hz) / 0.5333
*/
constexpr auto _YFS402B = 32; // Q(L/m)

/*
    FLOW_CHARACTERISTICS_CODE:
    596 pulses = 1 liter

    f(hz) = Q(L/s) * 596
    f(hz) = [Q(L/m) * 596] / 60 -> f(hz) = Q(L/m) * 9.93
    f(hz) = [Q(L/h) * 596] / 60 / 60 -> f(hz) = Q(L/h) * 0.1655

    Q(L/s) = f(hz) / 596
    Q(L/m) = [f(hz) / 596] * 60 -> Q(L/m) = f(hz) / 9.93
    Q(L/h) = [f(hz) / 596] * 60 * 60 -> Q(L/h) = f(hz) / 0.1655
*/
constexpr auto _SS_FLOW1 = 9.93;

/*
    FLOW_CHARACTERISTICS_CODE: YF-B1-S
    1077 pulses = 1 liter

    f(hz) = Q(L/s) * 1077
    f(hz) = [Q(L/m) * 1077] / 60 -> f(hz) = Q(L/m) * 17.95
    f(hz) = [Q(L/h) * 1077] / 60 / 60 -> f(hz) = Q(L/h) * 0.2992

    Q(L/s) = f(hz) / 1077
    Q(L/m) = [f(hz) / 1077] * 60 -> Q(L/m) = f(hz) / 17.95
    Q(L/h) = [f(hz) / 1077] * 60 * 60 -> Q(L/h) = f(hz) / 0.2992
*/
constexpr auto _SS_FLOW2 = 17.95; // Q(L/m)

/*
    FLOW_CHARACTERISTICS_CODE: MH-01
    1650 pulses = 1 liter

    f(hz) = Q(L/s) * 1650
    f(hz) = [Q(L/m) * 1650] / 60 -> f(hz) = Q(L/m) * 27.50
    f(hz) = [Q(L/h) * 1650] / 60 / 60 -> f(hz) = Q(L/h) * 0.4583

    Q(L/s) = f(hz) / 1650
    Q(L/m) = [f(hz) / 1650] * 60 -> Q(L/m) = f(hz) / 27.50
    Q(L/h) = [f(hz) / 1650] * 60 * 60 -> Q(L/h) = f(hz) / 0.4583
*/
constexpr auto _MH01 = 27.50; // Q(L/m)

// Per-unit values come from build flags in platformio.ini.
// The defaults below are only used if a build doesn't set them.
#ifndef FLOW_PIN
#define FLOW_PIN 13
#endif
#ifndef FLOW_CAL
#define FLOW_CAL 27.50 // pulses per (L/min)
#endif

// Production: dev-kit
std::vector<flowmeter_cfg_t> FLOW_CFGS{
    {
        .id = "flow",
        .sensor_pin = FLOW_PIN,
        // .calibration_factor = _YFS402B,
        .calibration_factor = FLOW_CAL,
        .percent_correction_factor = 1.00,
    },
};

std::vector<tds_sensor_cfg_t> TDS_CFGS{
    {
        .id = "RO_Water_TDS",
        .sensor_pin = 34,
        .tds_factor = .82,
    },
    {
        .id = "City_Water_TDS",
        .sensor_pin = 35,
        .tds_factor = .54,
    },
};