#pragma once
#include <stdint.h>

namespace Power {
void begin();          // switches on peripheral power rail
uint32_t batteryMv();  // averaged battery voltage
int batteryPercent();  // 0..100
const char* batterySymbol();
}
