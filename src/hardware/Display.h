#pragma once
#include <SPI.h>
#include <lvgl.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Display (ST7789 via TFT_eSPI) + LVGL display driver.
namespace Display {
void begin();
lv_display_t* lvDisplay();
void setBacklight(bool on);
// SPI bus instance used by the display; the SD card must use the same one.
SPIClass& spi();
}

// The display, SD card and LoRa radio share one SPI bus. Everything that talks
// to the bus from another task (e.g. the installer reading the SD card) must
// hold this lock.
namespace SpiBus {
void init();
void lock();
void unlock();
struct Guard {
    Guard() { lock(); }
    ~Guard() { unlock(); }
};
}
