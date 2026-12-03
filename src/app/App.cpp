#include "App.h"
#include <Arduino.h>
#include <esp_ota_ops.h>
#include "BootManager.h"
#include "Settings.h"
#include "config.h"
#include "hardware/Display.h"
#include "hardware/Input.h"
#include "hardware/Power.h"
#include "net/CatalogClient.h"
#include "net/WiFiManager.h"
#include "storage/LittleFSManager.h"
#include "storage/SlotStorage.h"
#include "ui/UIManager.h"

namespace App {
void setup() {
    Serial.begin(115200);
    Power::begin();
    delay(50);  // let the keyboard MCU come up

    Display::begin();
    Input::begin();
    Settings::load();
    UIManager::begin();
    UIManager::showSplash();

    // "Hold a key" while the splash is visible keeps us in the launcher.
    const bool stay = Input::anyKeyHeld(BOOT_HOLD_CHECK_MS);

    if (!LittleFSManager::begin()) Serial.println("[tboot] LittleFS mount failed");
    SlotStorage::ensureLayout();

    // The launcher is running, so no slot is active right now.
    SlotStorage::markActive(-1);

    WiFiManager::begin();
    CatalogClient::loadCache();

    const int last = Settings::lastSlot;
    if (!stay && Settings::autoBoot && last >= 0 && BootManager::info(last).valid)
        UIManager::show(ScreenId::AutoBoot, last);
    else
        UIManager::show(ScreenId::Dashboard);

    Serial.printf("[tboot] %s %s ready, running from %s\n", TBOOT_NAME, TBOOT_VERSION,
                  esp_ota_get_running_partition()->label);
}

void loop() {
    lv_timer_handler();
    WiFiManager::loop();
    delay(5);
}
}  // namespace App
