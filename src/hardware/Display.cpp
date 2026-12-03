#include "Display.h"
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <esp_heap_caps.h>
#include "config.h"

namespace {
TFT_eSPI tft;
lv_display_t* disp = nullptr;
SemaphoreHandle_t spiMutex = nullptr;
constexpr int kBufLines = 40;

uint32_t tickCb() { return millis(); }

void flushCb(lv_display_t* d, const lv_area_t* area, uint8_t* px) {
    const uint32_t w = lv_area_get_width(area);
    const uint32_t h = lv_area_get_height(area);
    SpiBus::Guard g;
    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushColors(reinterpret_cast<uint16_t*>(px), w * h, true);
    tft.endWrite();
    lv_display_flush_ready(d);
}
}  // namespace

namespace SpiBus {
void init() {
    if (!spiMutex) spiMutex = xSemaphoreCreateRecursiveMutex();
}
void lock() { xSemaphoreTakeRecursive(spiMutex, portMAX_DELAY); }
void unlock() { xSemaphoreGiveRecursive(spiMutex); }
}  // namespace SpiBus

namespace Display {
void begin() {
    SpiBus::init();
    // Keep the other SPI devices deselected before the bus starts.
    pinMode(PIN_SD_CS, OUTPUT);
    digitalWrite(PIN_SD_CS, HIGH);
    pinMode(PIN_RADIO_CS, OUTPUT);
    digitalWrite(PIN_RADIO_CS, HIGH);

    tft.begin();
    tft.setRotation(SCREEN_ROTATION);
    tft.fillScreen(TFT_BLACK);
    setBacklight(true);

    lv_init();
    lv_tick_set_cb(tickCb);

    const size_t bufBytes = SCREEN_W * kBufLines * sizeof(uint16_t);
    void* buf1 = heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    void* buf2 = heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    disp = lv_display_create(SCREEN_W, SCREEN_H);
    lv_display_set_flush_cb(disp, flushCb);
    lv_display_set_buffers(disp, buf1, buf2, bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
}

lv_display_t* lvDisplay() { return disp; }

SPIClass& spi() { return tft.getSPIinstance(); }

void setBacklight(bool on) {
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, on ? HIGH : LOW);
}
}  // namespace Display
