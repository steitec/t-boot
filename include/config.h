#pragma once
// ---------------------------------------------------------------------------
//  T-Boot global configuration: pinout, versions, URLs, tunables
// ---------------------------------------------------------------------------

#define TBOOT_NAME    "T-Boot"
#include "tboot_version.h"  // TBOOT_VERSION, generated from git tags by scripts/tboot_version.py

// --- LilyGO T-Deck pinout ----------------------------------------------------
#define PIN_POWER_ON      10   // must be HIGH to power peripherals (keyboard, LoRa, ...)
#define PIN_I2C_SDA       18
#define PIN_I2C_SCL       8
#define PIN_SPI_SCK       40
#define PIN_SPI_MISO      38
#define PIN_SPI_MOSI      41
#define PIN_TFT_CS        12
#define PIN_TFT_DC        11
#define PIN_TFT_BL        42
#define PIN_SD_CS         39
#define SD_SPI_HZ         20000000   // SD card clock on the shared SPI bus
#define PIN_RADIO_CS      9    // held HIGH so the LoRa chip stays off the shared SPI bus
#define PIN_BAT_ADC       4
#define PIN_TOUCH_INT     16
#define PIN_KB_INT        46

// Trackball (pulse outputs) + trackball click (also the BOOT strapping pin)
#define PIN_TB_UP         3
#define PIN_TB_DOWN       15
#define PIN_TB_LEFT       1
#define PIN_TB_RIGHT      2
#define PIN_TB_PRESS      0

// --- I2C devices ---------------------------------------------------------------
#define KB_I2C_ADDR       0x55
#define TOUCH_I2C_ADDR    0x5D   // GT911 (alternative address 0x14 is probed too)
#define TOUCH_I2C_ADDR_2  0x14

// --- Display -------------------------------------------------------------------
#define SCREEN_W          320
#define SCREEN_H          240
#define SCREEN_ROTATION   1
// GT911 reports portrait coordinates; map to landscape. Verify on hardware.
#define TOUCH_SWAP_XY     1
#define TOUCH_INVERT_X    0
#define TOUCH_INVERT_Y    1
#define TOUCH_RAW_W       240
#define TOUCH_RAW_H       320

// --- Battery ---------------------------------------------------------------------
// Voltage divider on PIN_BAT_ADC. To calibrate a device: unplug USB (with USB the ADC sees
// the USB supply, not the battery), open Settings > About, measure the battery with a
// multimeter at the same time and set this to multimeter mV / ADC pin mV.
// The discharge curve lives in lib/BatteryGauge.
#define BAT_DIVIDER       2.0f

// --- Slots / storage -------------------------------------------------------------
#define SLOT_COUNT        2
#define STORAGE_LABEL     "storage"
#define STORAGE_MOUNT     "/fs"
#define SYSTEM_DIR        "/system"
#define SHARED_DIR        "/shared"
#define CATALOG_CACHE     "/system/catalog.json"
#define ACTIVE_SLOT_FILE  "/system/active_slot"

// --- Boot behaviour ----------------------------------------------------------------
#define BOOT_HOLD_CHECK_MS     600   // window after power-on to detect "stay in launcher"
#define DEFAULT_AUTOBOOT_S     5

// --- Online catalog ------------------------------------------------------------------
// JSON format: see docs/catalog.example.json. Maintained with scripts/catalog_add.py.
#define CATALOG_URL  "https://raw.githubusercontent.com/steitec/t-boot-catalog/main/catalog.json"

// --- T-Boot updates ---------------------------------------------------------------------
// Signed description of the newest T-Boot, see lib/UpdateInfo and scripts/sign_update.py.
#ifndef TBOOT_UPDATE_URL
#define TBOOT_UPDATE_URL  "https://steitec.github.io/t-boot/update.json"
#endif
#define WEB_FLASHER_URL   "steitec.github.io/t-boot"  // as shown to the user
#define UPDATE_CACHE      "/system/update.json"

// --- Time ------------------------------------------------------------------------------
#define NTP_SERVER   "pool.ntp.org"
#define TZ_INFO      "CET-1CEST,M3.5.0,M10.5.0/3"

// --- spiffs partition (LittleFS of unmodified firmwares, e.g. Meshtastic) ----------------
#define SPIFFS_LABEL      "spiffs"
#define VAULT_STATE_FILE  "/system/spiffs_vault"
#define VAULT_SD_DIR      "/tboot/spiffs"
