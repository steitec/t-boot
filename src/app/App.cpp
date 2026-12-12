#include "App.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_ota_ops.h>
#include "BootManager.h"
#include "PowerSave.h"
#include "SelfState.h"
#include "Settings.h"
#include "config.h"
#include "hardware/Display.h"
#include "hardware/Input.h"
#include "hardware/Power.h"
#include "installer/SelfUpdater.h"
#include "net/CatalogClient.h"
#include "net/UpdateCheck.h"
#include "net/WiFiManager.h"
#include "storage/LittleFSManager.h"
#include "storage/SlotStorage.h"
#include "storage/SpiffsVault.h"
#include "storage/StorageMigration.h"
#include "ui/DebugConsole.h"
#include "ui/UIManager.h"
#include "ui/components/Widgets.h"
#include "ui/screens/Screens.h"

namespace {
constexpr uint32_t kConfirmAfterMs = 3000;  // the main loop ran that long: this T-Boot works
uint32_t readyMs = 0;
bool confirmed = false;
}  // namespace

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

    String moveDetail;
    const auto moved = StorageMigration::run(
        moveDetail, []() { UIManager::splashStatus("Moving storage - do not switch off..."); });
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
    SelfState::clearOtadata();
    SelfUpdater::repair([]() { UIManager::splashStatus("Repairing T-Boot - do not switch off..."); });

    WiFiManager::begin();
    CatalogClient::loadCache();
    UpdateCheck::begin();
    BootManager::identifyFromCatalog(false);

    PowerSave::begin();

    const int last = Settings::lastSlot;
    const bool lastValid = last >= 0 && BootManager::info(last).valid;
    Serial.printf("[tboot] boot: reset=%d held=%s autoboot=%d last=%d valid=%d\n", static_cast<int>(esp_reset_reason()),
                  stay ? heldWhat.c_str() : "no", Settings::autoBoot, last, lastValid);
    const bool storageOk = moved == StorageMigration::Result::Done;
    // After an update the dashboard shows how it went.
    const bool updated = !UpdateCheck::installed().isEmpty() || !UpdateCheck::failed().isEmpty();
    if (!stay && Settings::autoBoot && lastValid && storageOk && !updated)
        UIManager::show(ScreenId::AutoBoot, last);
    else
        UIManager::show(ScreenId::Dashboard);

    if (moved == StorageMigration::Result::NeedSd)
        Dialogs::message("SD card needed", "The stored data has to be moved once. Insert an SD card and restart T-Boot.");
    else if (moved == StorageMigration::Result::Partial)
        Dialogs::message("Storage moved", "Not enough room for: " + moveDetail +
                                              ". A copy is on the SD card in /tboot/storage-backup-old.bin.");
    else if (moved == StorageMigration::Result::Failed)
        Dialogs::message("Storage not moved", moveDetail + ". Restart T-Boot to try again.");

    UpdateScreen::showOutcome();

    readyMs = millis();
    Serial.printf("[tboot] place %d, layout %d\n", SelfState::place(), SelfState::layoutOk() ? 2 : 1);
    Serial.printf("[tboot] %s %s ready, running from %s\n", TBOOT_NAME, TBOOT_VERSION,
                  esp_ota_get_running_partition()->label);
}

void loop() {
    lv_timer_handler();
    PowerSave::loop();
    WiFiManager::loop();
    UpdateCheck::loop();
    DebugConsole::poll();
    if (!confirmed && millis() - readyMs >= kConfirmAfterMs) {
        confirmed = true;
        SelfState::confirm();
    }
    delay(5);
}
}  // namespace App
