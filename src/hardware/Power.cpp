#include "Power.h"
#include <Arduino.h>
#include <lvgl.h>
#include "config.h"

namespace Power {
void begin() {
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);
    analogReadResolution(12);
}

uint32_t batteryMv() {
    uint32_t sum = 0;
    for (int i = 0; i < 8; ++i) sum += analogReadMilliVolts(PIN_BAT_ADC);
    return static_cast<uint32_t>((sum / 8) * BAT_DIVIDER);
}

int batteryPercent() {
    const int mv = static_cast<int>(batteryMv());
    const int pct = (mv - BAT_MV_EMPTY) * 100 / (BAT_MV_FULL - BAT_MV_EMPTY);
    return constrain(pct, 0, 100);
}

const char* batterySymbol() {
    const int p = batteryPercent();
    if (p > 85) return LV_SYMBOL_BATTERY_FULL;
    if (p > 60) return LV_SYMBOL_BATTERY_3;
    if (p > 35) return LV_SYMBOL_BATTERY_2;
    if (p > 10) return LV_SYMBOL_BATTERY_1;
    return LV_SYMBOL_BATTERY_EMPTY;
}
}  // namespace Power
