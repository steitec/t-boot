#pragma once
#include <stdint.h>

namespace Power {
void begin();          // switches on peripheral power rail
void sample();         // takes one battery reading; call periodically (status bar timer)
uint32_t pinMv();      // averaged voltage at the ADC pin (before the divider)
uint32_t batteryMv();  // raw averaged battery voltage (no smoothing)
int filteredMv();      // smoothed battery voltage, as used for the percentage
int batteryPercent();  // smoothed 0..100, -1 before the first sample
bool charging();       // USB host attached or voltage above full
const char* batterySymbol();
}
