#pragma once
#include <Arduino.h>

// Launcher settings, persisted in the system NVS (namespace "tboot").
namespace Settings {
void load();
void save();

extern bool autoBoot;        // boot last slot automatically
extern uint8_t autoBootSec;  // countdown before auto boot
extern bool darkTheme;
extern bool wifiOn;         // WiFi switch; off = radio stays off in T-Boot (slots are not affected)
extern bool updateCheck;    // look for a new T-Boot when WiFi is connected
extern int8_t lastSlot;      // -1 = none
extern uint8_t kbLight;      // keyboard light level 0 off .. 3 high (T-Keyboard firmware only)
extern uint8_t sleepMin;     // minutes without input until sleep, 0 = off (T-Keyboard firmware only)
}
