#include "Power.h"
#include <Arduino.h>
#include <BatteryGauge.h>
#include <lvgl.h>
#include "config.h"

namespace Power {
namespace {
battery::Gauge gauge;
}

void begin() {
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);
    analogReadResolution(12);
}

uint32_t pinMv() {
    uint32_t sum = 0;
    for (int i = 0; i < 16; ++i) sum += analogReadMilliVolts(PIN_BAT_ADC);
    return sum / 16;
}

uint32_t batteryMv() { return static_cast<uint32_t>(pinMv() * BAT_DIVIDER); }

int filteredMv() { return gauge.filteredMv(); }

void sample() { gauge.addSample(static_cast<int>(batteryMv()), HWCDC::isPlugged()); }

int batteryPercent() { return gauge.percent(); }

bool charging() { return gauge.charging(); }

const char* batterySymbol() {
    if (gauge.charging()) return LV_SYMBOL_CHARGE;
    const int p = gauge.percent();
    if (p > 85) return LV_SYMBOL_BATTERY_FULL;
    if (p > 60) return LV_SYMBOL_BATTERY_3;
    if (p > 35) return LV_SYMBOL_BATTERY_2;
    if (p > 10) return LV_SYMBOL_BATTERY_1;
    return LV_SYMBOL_BATTERY_EMPTY;
}
}  // namespace Power
