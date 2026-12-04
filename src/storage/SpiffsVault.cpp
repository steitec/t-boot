#include "SpiffsVault.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <SD.h>
#include <SpiffsVaultPlan.h>
#include <esp_partition.h>
#include <array>
#include <cstring>
#include <memory>
#include "LittleFSManager.h"
#include "SdCard.h"
#include "app/Settings.h"
#include "config.h"
#include "hardware/Display.h"

namespace {
constexpr size_t kChunk = 4096;

const esp_partition_t* partition() {
    return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, SPIFFS_LABEL);
}

String backupPath(int slot);

// The backup file and its leftovers of an interrupted backup, newest first.
std::array<String, 3> backupFiles(int slot) {
    const String path = backupPath(slot);
    return {path, path + ".tmp", path + ".bak"};
}

String backupPath(int slot) {
    if (slot == vault::kOrphan) return String(VAULT_SD_DIR) + "/orphan.bin";
    return String(VAULT_SD_DIR) + "/slot" + slot + ".bin";
}

// A LittleFS superblock ("littlefs" at offset 8 of block 0 or 1). Anything else
// (blank flash, leftovers of an older partition layout) is not worth keeping.
bool hasLittleFs(const esp_partition_t* p) {
    for (size_t block = 0; block < 2; ++block) {
        char buf[16];
        if (esp_partition_read(p, block * kChunk, buf, sizeof(buf)) == ESP_OK && memcmp(buf + 8, "littlefs", 8) == 0)
            return true;
    }
    return false;
}

bool sizeIs(const String& path, size_t size) {
    File f = SD.open(path, FILE_READ);
    if (!f) return false;
    const bool ok = !f.isDirectory() && f.size() == size;
    f.close();
    return ok;
}

// Newest complete backup of a slot. backup() goes path -> .bak, .tmp -> path,
// so after an interruption the complete .tmp is newer than the .bak.
String findBackup(int slot, size_t size) {
    SpiBus::Guard g;
    for (const String& cand : backupFiles(slot))
        if (sizeIs(cand, size)) return cand;
    return "";
}

uint8_t sdBackups(const esp_partition_t* p) {
    uint8_t mask = 0;
    if (!p || !SdCard::mount()) return mask;
    for (int i = 0; i < SLOT_COUNT; ++i)
        if (!findBackup(i, p->size).isEmpty()) mask |= static_cast<uint8_t>(1u << i);
    return mask;
}

int nvsActiveSlot() {
    Preferences pr;
    if (!pr.begin("tboot", true)) return vault::kNone;
    const int slot = pr.getChar("active", vault::kNone);
    pr.end();
    return slot;
}

bool store(const vault::State& s) {
    if (!LittleFSManager::mounted()) return false;
    File f = LittleFS.open(VAULT_STATE_FILE, "w");
    if (!f) {
        Serial.println("[vault] cannot open state file");
        return false;
    }
    const std::string text = vault::serialize(s);
    const bool ok = f.print(text.c_str()) == text.size();
    f.close();
    if (!ok) Serial.println("[vault] cannot write state file");
    return ok;
}

vault::State load() {
    vault::State s;
    if (!LittleFSManager::mounted()) return s;  // known = false: leave the partition alone
    if (LittleFS.exists(VAULT_STATE_FILE)) {
        File f = LittleFS.open(VAULT_STATE_FILE, "r");
        if (f) {
            s = vault::parse(f.readString().c_str());
            f.close();
        }
        if (s.known) return s;
    }
    // No (readable) state: first start with the vault, or storage was lost.
    // Keep data already in the partition and pick up backups found on SD.
    const esp_partition_t* p = partition();
    s = vault::adopt(Settings::lastSlot, nvsActiveSlot(), SLOT_COUNT, p && hasLittleFs(p), sdBackups(p));
    Serial.printf("[vault] new state: owner %d, backups 0x%02x\n", s.owner, s.backupMask);
    store(s);
    return s;
}

bool erasePartition(const esp_partition_t* p) { return esp_partition_erase_range(p, 0, p->size) == ESP_OK; }

// Partition -> SD. Writes .tmp first, so a failed write never touches the old backup.
bool backup(const esp_partition_t* p, int slot) {
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[kChunk]);
    if (!buf) return false;
    const uint32_t t0 = millis();
    SpiBus::Guard g;
    SD.mkdir("/tboot");
    SD.mkdir(VAULT_SD_DIR);
    const String path = backupPath(slot);
    const String tmp = path + ".tmp";
    const String bak = path + ".bak";
    bool ok = false;
    // Overwrite the .tmp of the previous backup in place when it has the right
    // size: freeing and allocating 1 MB of clusters on every backup is slow.
    File f = sizeIs(tmp, p->size) ? SD.open(tmp, "r+") : SD.open(tmp, FILE_WRITE);
    if (f) {
        ok = true;
        for (size_t off = 0; ok && off < p->size; off += kChunk)
            ok = esp_partition_read(p, off, buf.get(), kChunk) == ESP_OK && f.write(buf.get(), kChunk) == kChunk;
        f.close();
    }
    ok = ok && sizeIs(tmp, p->size);
    if (ok) {
        SD.remove(bak);
        if (SD.exists(path)) ok = SD.rename(path, bak);
        ok = ok && SD.rename(tmp, path);
        if (ok) SD.rename(bak, tmp);  // keep the old file as the next .tmp
    } else {
        SD.remove(tmp);
    }
    if (!ok) SdCard::invalidate();
    Serial.printf("[vault] backup %s: %s (%lu ms)\n", path.c_str(), ok ? "ok" : "FAILED", millis() - t0);
    return ok;
}

// SD -> partition.
bool restore(const esp_partition_t* p, const String& file) {
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[kChunk]);
    if (!buf) return false;
    SpiBus::Guard g;
    File f = SD.open(file, FILE_READ);
    bool ok = f && erasePartition(p);
    for (size_t off = 0; ok && off < p->size; off += kChunk)
        ok = f.read(buf.get(), kChunk) == kChunk && esp_partition_write(p, off, buf.get(), kChunk) == ESP_OK;
    if (f) f.close();
    if (!ok) SdCard::invalidate();
    Serial.printf("[vault] restore %s: %s\n", file.c_str(), ok ? "ok" : "FAILED");
    return ok;
}

String slotName(int slot) { return slot == vault::kOrphan ? String("an unknown slot") : String("slot ") + (slot + 1); }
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
        if (!store(vault::afterSameSlotLaunch(s, slot))) Serial.println("[vault] state not saved (same slot)");
        return true;
    }
    const bool sd = SdCard::mount();
    const vault::LaunchPlan plan = vault::planLaunch(s, slot, sd);
    if (plan.refuse) {
        error = vault::dirty(s) ? String("Insert the SD card: the data of ") + slotName(s.owner) +
                                      " must be saved before slot " + (slot + 1) + " can start."
                                : String("Insert the SD card: the saved data of slot ") + (slot + 1) + " is on it.";
        return false;
    }
    String source;
    if (plan.restore) {
        source = findBackup(slot, p->size);
        if (source.isEmpty()) {
            error = String("The saved data of slot ") + (slot + 1) + " on the SD card is missing or damaged.";
            return false;
        }
    }
    if (plan.backupOwner) {
        if (!backup(p, s.owner)) {
            error = String("Saving the data of ") + slotName(s.owner) + " to the SD card failed.";
            return false;
        }
        s = vault::afterBackup(s);
    }
    // From here on the partition belongs to nobody until the switch is complete.
    s = vault::beforeDestructive(s);
    if (!store(s)) {
        error = "T-Boot could not write its state (storage full?).";
        return false;
    }
    if (plan.restore && !restore(p, source)) {
        error = String("Restoring the data of slot ") + (slot + 1) + " failed.";
        return false;
    }
    if (plan.erase && !erasePartition(p)) {
        error = "Erasing the spiffs partition failed.";
        return false;
    }
    if (!store(vault::afterSwitch(s, slot))) {
        error = "T-Boot could not write its state (storage full?).";
        return false;
    }
    return true;
}

void wipe(int slot) {
    vault::State s = load();
    if (!s.known) return;
    if (SdCard::mount()) {
        SpiBus::Guard g;
        for (const String& f : backupFiles(slot)) SD.remove(f);
    }
    const esp_partition_t* p = partition();
    if (p && s.owner == slot) erasePartition(p);
    store(vault::afterWipe(s, slot));
}

void reset() {
    const esp_partition_t* p = partition();
    if (p) erasePartition(p);
    if (SdCard::mount()) {
        SpiBus::Guard g;
        for (int i = vault::kOrphan; i < SLOT_COUNT; ++i) {
            if (i == vault::kNone) continue;
            for (const String& f : backupFiles(i)) SD.remove(f);
        }
    }
    vault::State s;
    s.known = true;
    store(s);
}
}  // namespace SpiffsVault
