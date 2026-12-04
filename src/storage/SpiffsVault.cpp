#include "SpiffsVault.h"
#include <LittleFS.h>
#include <SD.h>
#include <SpiffsVaultPlan.h>
#include <esp_partition.h>
#include <memory>
#include "LittleFSManager.h"
#include "app/Settings.h"
#include "SdCard.h"
#include "config.h"
#include "hardware/Display.h"

namespace {
constexpr size_t kChunk = 4096;

const esp_partition_t* partition() {
    return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, SPIFFS_LABEL);
}

String backupPath(int slot) { return String(VAULT_SD_DIR) + "/slot" + slot + ".bin"; }

bool blank(const esp_partition_t* p) {
    uint32_t buf[64];
    for (size_t off = 0; off < p->size; off += kChunk) {  // first 256 bytes of each block
        if (esp_partition_read(p, off, buf, sizeof(buf)) != ESP_OK) return false;
        for (uint32_t w : buf)
            if (w != 0xFFFFFFFFu) return false;
    }
    return true;
}

vault::State load() {
    vault::State s;
    if (!LittleFSManager::mounted()) return s;  // known = false
    if (!LittleFS.exists(VAULT_STATE_FILE)) {
        // First start with the vault (or storage was lost): keep data that is
        // already in the partition and credit it to the slot that ran last.
        const esp_partition_t* p = partition();
        s = vault::adopt(Settings::lastSlot, !p || blank(p));
        Serial.printf("[vault] no state file, owner = %d\n", s.owner);
        return s;
    }
    File f = LittleFS.open(VAULT_STATE_FILE, "r");
    if (!f) return s;
    String text = f.readString();
    f.close();
    return vault::parse(text.c_str());
}

void store(const vault::State& s) {
    if (!LittleFSManager::mounted()) return;
    File f = LittleFS.open(VAULT_STATE_FILE, "w");
    if (!f) {
        Serial.println("[vault] cannot write state");
        return;
    }
    f.print(vault::serialize(s).c_str());
    f.close();
}

bool erasePartition(const esp_partition_t* p) { return esp_partition_erase_range(p, 0, p->size) == ESP_OK; }

// Partition -> SD (via .tmp, so an old backup survives a failed write).
bool backup(const esp_partition_t* p, int slot) {
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[kChunk]);
    if (!buf) return false;
    SpiBus::Guard g;
    SD.mkdir("/tboot");
    SD.mkdir(VAULT_SD_DIR);
    const String path = backupPath(slot);
    const String tmp = path + ".tmp";
    SD.remove(tmp);
    File f = SD.open(tmp, FILE_WRITE);
    if (!f) return false;
    bool ok = true;
    for (size_t off = 0; ok && off < p->size; off += kChunk) {
        ok = esp_partition_read(p, off, buf.get(), kChunk) == ESP_OK && f.write(buf.get(), kChunk) == kChunk;
    }
    f.close();
    if (ok) {
        File chk = SD.open(tmp, FILE_READ);
        ok = chk && chk.size() == p->size;
        if (chk) chk.close();
    }
    if (ok) {
        SD.remove(path);
        ok = SD.rename(tmp, path);
    }
    if (!ok) SD.remove(tmp);
    Serial.printf("[vault] backup slot %d -> %s: %s\n", slot, path.c_str(), ok ? "ok" : "FAILED");
    return ok;
}

enum class Restore { Ok, BadFile, WriteFailed };

// SD -> partition. The partition is only touched once the file looks right.
Restore restore(const esp_partition_t* p, int slot) {
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[kChunk]);
    if (!buf) return Restore::BadFile;
    SpiBus::Guard g;
    File f = SD.open(backupPath(slot), FILE_READ);
    if (!f || f.size() != p->size) {
        if (f) f.close();
        Serial.printf("[vault] backup of slot %d missing or wrong size\n", slot);
        return Restore::BadFile;
    }
    bool ok = erasePartition(p);
    for (size_t off = 0; ok && off < p->size; off += kChunk) {
        ok = f.read(buf.get(), kChunk) == kChunk && esp_partition_write(p, off, buf.get(), kChunk) == ESP_OK;
    }
    f.close();
    Serial.printf("[vault] restore slot %d: %s\n", slot, ok ? "ok" : "FAILED");
    return ok ? Restore::Ok : Restore::WriteFailed;
}
}  // namespace

namespace SpiffsVault {
bool bootBackup(void (*announce)(int slot)) {
    const esp_partition_t* p = partition();
    vault::State s = load();
    if (!p || !vault::needsBootBackup(s) || !SdCard::mount()) return true;
    if (announce) announce(s.owner);
    if (!backup(p, s.owner)) return false;
    store(vault::afterBackup(s));
    return true;
}

bool prepareLaunch(int slot, String& error) {
    const esp_partition_t* p = partition();
    vault::State s = load();
    if (!p || !s.known) {
        Serial.println("[vault] no spiffs partition or state unknown, leaving it alone");
        return true;
    }
    if (s.owner == slot) {
        store(vault::afterSameSlotLaunch(s, slot));
        return true;
    }
    const bool sd = SdCard::mount();
    const vault::LaunchPlan plan = vault::planLaunch(s, slot, sd);
    if (plan.refuse) {
        error = s.owner >= 0 && vault::dirty(s)
                    ? String("Insert the SD card: the data of slot ") + (s.owner + 1) +
                          " must be saved before slot " + (slot + 1) + " can start."
                    : String("Insert the SD card: the saved data of slot ") + (slot + 1) + " is on it.";
        return false;
    }
    if (plan.backupOwner) {
        if (!backup(p, s.owner)) {
            error = String("Saving the data of slot ") + (s.owner + 1) + " to the SD card failed.";
            return false;
        }
        s = vault::afterBackup(s);
        store(s);
    }
    if (plan.restore) {
        const Restore r = restore(p, slot);
        if (r == Restore::BadFile) {
            error = String("The saved data of slot ") + (slot + 1) + " on the SD card is damaged.";
            return false;
        }
        if (r == Restore::WriteFailed) {
            // The former owner is saved already; the partition content is undefined now.
            s.owner = vault::kNone;
            s.lastLaunched = vault::kNone;
            store(s);
            error = String("Restoring the data of slot ") + (slot + 1) + " failed.";
            return false;
        }
    } else if (plan.erase && !erasePartition(p)) {
        error = "Erasing the spiffs partition failed.";
        return false;
    }
    store(vault::afterSwitch(s, slot));
    return true;
}

void wipe(int slot) {
    vault::State s = load();
    if (!s.known) return;
    if (SdCard::mount()) {
        SpiBus::Guard g;
        SD.remove(backupPath(slot));
    }
    const esp_partition_t* p = partition();
    if (p && s.owner == slot) erasePartition(p);
    store(vault::afterWipe(s, slot));
}

void reset() {
    const esp_partition_t* p = partition();
    if (p) erasePartition(p);
    vault::State s;
    s.known = true;
    store(s);
}
}  // namespace SpiffsVault
