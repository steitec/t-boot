#include "App.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_ota_ops.h>
#include "BootManager.h"
#include "PowerSave.h"
#include "Settings.h"
#include "config.h"
#include "hardware/Display.h"
#include "hardware/Input.h"
#include "hardware/Power.h"
#include "net/CatalogClient.h"
#include "net/WiFiManager.h"
#include "storage/LittleFSManager.h"
#include "storage/SlotStorage.h"
#include "storage/SpiffsVault.h"
#include "ui/DebugConsole.h"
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
    String heldWhat;
    const bool stay = Input::anyKeyHeld(BOOT_HOLD_CHECK_MS, &heldWhat);
    if (stay) UIManager::splashStatus("Key detected - staying in launcher");

    if (!LittleFSManager::begin()) Serial.println("[tboot] LittleFS mount failed");
    SlotStorage::ensureLayout();
    // Migration from the 3-slot layout: drop metadata and data folder of the former slot 3.
    BootManager::clearMeta(2);
    if (LittleFSManager::mounted() && LittleFS.exists("/slot2")) LittleFSManager::removeRecursive("/slot2");
    // Save the data the last firmware left in the spiffs partition to the SD card.
    SpiffsVault::bootBackup([](int slot) { UIManager::splashStatus(String("Saving data of slot ") + (slot + 1) + "..."); });

    // The launcher is running, so no slot is active right now.
    SlotStorage::markActive(-1);
    // The T-Boot bootloader brings us here on every hard reset, while otadata
    // may still point to the last slot. Clear it so that a soft restart of
    // T-Boot itself (reboot button, crash) comes back to T-Boot.
    const esp_partition_t* factory =
        esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (factory && esp_ota_get_boot_partition() != factory) esp_ota_set_boot_partition(factory);

    WiFiManager::begin();
    CatalogClient::loadCache();
    BootManager::identifyFromCatalog(false);

    PowerSave::begin();

    const int last = Settings::lastSlot;
    const bool lastValid = last >= 0 && BootManager::info(last).valid;
    Serial.printf("[tboot] boot: reset=%d held=%s autoboot=%d last=%d valid=%d\n", static_cast<int>(esp_reset_reason()),
                  stay ? heldWhat.c_str() : "no", Settings::autoBoot, last, lastValid);
    if (!stay && Settings::autoBoot && lastValid)
        UIManager::show(ScreenId::AutoBoot, last);
    else
        UIManager::show(ScreenId::Dashboard);

    Serial.printf("[tboot] %s %s ready, running from %s\n", TBOOT_NAME, TBOOT_VERSION,
                  esp_ota_get_running_partition()->label);
}

void loop() {
    lv_timer_handler();
    PowerSave::loop();
    WiFiManager::loop();
    DebugConsole::poll();
    delay(5);
}
}  // namespace App
