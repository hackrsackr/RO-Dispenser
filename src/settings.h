#pragma once
#include <Arduino.h>

// Device settings stored in ESP32 flash (NVS) with the Preferences library.
// Loaded once in setup(). Changed over USB with the serial commands in main.cpp.

extern String g_ssid;
extern String g_pass;
extern String g_mqtt_host;   // empty means "use the default in flow_config.h"
extern uint16_t g_mqtt_port; // 0 means "use the default in flow_config.h"
extern String g_admin_token; // required for the /cal/ endpoints; empty disables them
extern double g_flow_cal;    // 0 means "use the build default"
extern uint32_t g_stall_ms;  // 0 disables the stall check; the max fill time stays on

void settingsLoad();
void settingsSaveWifi(const String &ssid, const String &pass);
void settingsSaveMqtt(const String &host, uint16_t port);
void settingsSaveToken(const String &token);
void settingsSaveFlowCal(double cal);
void settingsSaveStall(uint32_t ms);
