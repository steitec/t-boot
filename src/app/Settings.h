#pragma once
#include <Arduino.h>

// Launcher settings, persisted in the system NVS (namespace "tboot").
namespace Settings {
void load();
void save();

extern bool autoBoot;        // boot last slot automatically
extern uint8_t autoBootSec;  // countdown before auto boot
extern bool darkTheme;
extern int8_t lastSlot;      // -1 = none
}
