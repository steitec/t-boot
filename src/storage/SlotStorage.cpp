#include "SlotStorage.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <nvs_flash.h>
#include <nvs.h>
#include "LittleFSManager.h"
#include "SpiffsVault.h"
#include "config.h"

namespace SlotStorage {
String slotDir(int slot) { return String("/slot") + slot; }
String nvsNamespace(int slot) { return String("nvs_slot") + slot; }

void ensureLayout() {
    if (!LittleFSManager::mounted()) return;
    auto mk = [](const String& p) {
        if (!LittleFS.exists(p)) LittleFS.mkdir(p);
    };
    mk(SYSTEM_DIR);
    mk(SHARED_DIR);
    for (int i = 0; i < SLOT_COUNT; ++i) mk(slotDir(i));
}

size_t slotDataBytes(int slot) { return LittleFSManager::dirSize(slotDir(slot)); }

bool wipeSlotData(int slot) {
    bool ok = LittleFSManager::removeRecursive(slotDir(slot));
    if (LittleFSManager::mounted()) LittleFS.mkdir(slotDir(slot));
    // Its share of the spiffs partition (backup on SD, partition if it owns it).
    SpiffsVault::wipe(slot);
    // Clear the slot's isolated NVS namespace as well.
    nvs_handle_t h;
    if (nvs_open(nvsNamespace(slot).c_str(), NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    return ok;
}

void markActive(int slot) {
    Preferences p;
    p.begin("tboot", false);
    p.putChar("active", slot);
    p.end();
    if (!LittleFSManager::mounted()) return;
    File f = LittleFS.open(ACTIVE_SLOT_FILE, "w");
    if (f) {
        f.print(slot);
        f.close();
    }
}
}  // namespace SlotStorage
