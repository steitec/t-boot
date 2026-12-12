#include "BootManager.h"
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include "SelfState.h"
#include "Settings.h"
#include "net/CatalogClient.h"
#include "config.h"
#include "storage/SdCard.h"
#include "storage/SlotStorage.h"
#include "storage/SpiffsVault.h"

namespace {
String key(const char* base, int slot) { return String(base) + slot; }

// Short fingerprint of the app image (from its ELF SHA256) to detect slots
// that were rewritten outside T-Boot, so stale metadata is not shown.
String fingerprint(const esp_app_desc_t& d) {
    char buf[17];
    for (int i = 0; i < 8; ++i) snprintf(buf + i * 2, 3, "%02x", d.app_elf_sha256[i]);
    return buf;
}

// Size of a valid app image: header + segments (+ checksum/hash padding).
uint32_t imageLength(const esp_partition_t* p) {
    esp_image_header_t hdr;
    if (esp_partition_read(p, 0, &hdr, sizeof(hdr)) != ESP_OK || hdr.magic != ESP_IMAGE_HEADER_MAGIC) return 0;
    uint32_t off = sizeof(hdr);
    for (int i = 0; i < hdr.segment_count && i < ESP_IMAGE_MAX_SEGMENTS; ++i) {
        esp_image_segment_header_t seg;
        if (esp_partition_read(p, off, &seg, sizeof(seg)) != ESP_OK) return 0;
        off += sizeof(seg) + seg.data_len;
        if (off > p->size) return 0;
    }
    off += 1;                       // checksum byte
    off = (off + 15) & ~15u;        // padded to 16 bytes
    if (hdr.hash_appended) off += 32;
    return off;
}

// Hex sha256 of the first len bytes of the partition.
String flashSha256(const esp_partition_t* p, uint32_t len) {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    static uint8_t buf[4096];
    bool ok = true;
    for (uint32_t off = 0; off < len && ok; off += sizeof(buf)) {
        uint32_t n = min<uint32_t>(sizeof(buf), len - off);
        ok = esp_partition_read(p, off, buf, n) == ESP_OK;
        if (ok) mbedtls_sha256_update(&ctx, buf, n);
    }
    uint8_t d[32];
    mbedtls_sha256_finish(&ctx, d);
    mbedtls_sha256_free(&ctx);
    if (!ok) return "";
    char hex[65];
    for (int i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", d[i]);
    return hex;
}
}  // namespace

namespace BootManager {
const esp_partition_t* partition(int slot) {
    if (slot < 0 || slot >= SLOT_COUNT) return nullptr;
    auto sub = static_cast<esp_partition_subtype_t>(ESP_PARTITION_SUBTYPE_APP_OTA_0 + slot);
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, sub, nullptr);
}

SlotInfo info(int slot) {
    SlotInfo s;
    s.index = slot;
    s.part = partition(slot);
    if (!s.part) return s;
    s.slotSize = s.part->size;

    esp_app_desc_t desc;
    s.valid = esp_ota_get_partition_description(s.part, &desc) == ESP_OK;
    if (!s.valid) return s;

    Preferences p;
    p.begin("tboot_slots", true);
    s.name = p.getString(key("n", slot).c_str(), "");
    s.version = p.getString(key("v", slot).c_str(), "");
    s.catalogId = p.getString(key("id", slot).c_str(), "");
    s.imageSize = p.getUInt(key("sz", slot).c_str(), 0);
    const String fp = p.getString(key("fp", slot).c_str(), "");
    p.end();

    if (fp != fingerprint(desc)) {  // metadata belongs to another image
        s.name = "";
        s.version = "";
        s.catalogId = "";
        s.imageSize = 0;
    }

    if (s.name.isEmpty()) s.name = desc.project_name;
    if (s.version.isEmpty()) s.version = desc.version;
    if (s.imageSize == 0) s.imageSize = imageLength(s.part);
    return s;
}

void saveMeta(int slot, const String& name, const String& version, const String& catalogId, uint32_t size,
              const String& fileSha256) {
    Preferences p;
    p.begin("tboot_slots", false);
    p.putString(key("sh", slot).c_str(), fileSha256);
    p.remove(key("ck", slot).c_str());
    p.putString(key("n", slot).c_str(), name);
    p.putString(key("v", slot).c_str(), version);
    p.putString(key("id", slot).c_str(), catalogId);
    p.putUInt(key("sz", slot).c_str(), size);
    esp_app_desc_t desc;
    const esp_partition_t* part = partition(slot);
    if (part && esp_ota_get_partition_description(part, &desc) == ESP_OK)
        p.putString(key("fp", slot).c_str(), fingerprint(desc));
    p.end();
}

void clearMeta(int slot) {
    Preferences p;
    p.begin("tboot_slots", false);
    p.remove(key("n", slot).c_str());
    p.remove(key("v", slot).c_str());
    p.remove(key("id", slot).c_str());
    p.remove(key("sz", slot).c_str());
    p.remove(key("fp", slot).c_str());
    p.remove(key("sh", slot).c_str());
    p.remove(key("ck", slot).c_str());
    p.end();
}

void identifyFromCatalog(bool force) {
    const auto& entries = CatalogClient::entries();
    if (entries.empty()) return;
    for (int slot = 0; slot < SLOT_COUNT; ++slot) {
        SlotInfo s = info(slot);
        if (!s.valid || !s.catalogId.isEmpty()) continue;
        esp_app_desc_t desc;
        if (esp_ota_get_partition_description(s.part, &desc) != ESP_OK) continue;
        const String fp = fingerprint(desc);

        Preferences p;
        p.begin("tboot_slots", true);
        const bool metaValid = p.getString(key("fp", slot).c_str(), "") == fp;
        const String fileSha = metaValid ? p.getString(key("sh", slot).c_str(), "") : String();
        const String checked = p.getString(key("ck", slot).c_str(), "");
        p.end();
        if (!force && checked == fp) continue;

        const uint32_t len = imageLength(s.part);
        String imageSha;  // hashed only if an entry has the image's size
        const CatalogEntry* match = nullptr;
        for (const auto& e : entries) {
            String want = e.sha256;
            want.toLowerCase();
            if (want.isEmpty()) continue;
            if (!fileSha.isEmpty() && want == fileSha) { match = &e; break; }
            if (len && e.size == len) {
                if (imageSha.isEmpty()) imageSha = flashSha256(s.part, len);
                if (want == imageSha) { match = &e; break; }
            }
        }
        if (match) {
            Serial.printf("[tboot] slot %d identified as %s %s\n", slot + 1, match->name.c_str(),
                          match->version.c_str());
            saveMeta(slot, match->name, match->version, match->id, metaValid ? s.imageSize : len, fileSha);
        } else {
            p.begin("tboot_slots", false);
            p.putString(key("ck", slot).c_str(), fp);
            p.end();
        }
    }
}

bool launch(int slot, String& error) {
    const esp_partition_t* p = partition(slot);
    if (!p) { error = "Slot partition not found"; return false; }
    esp_app_desc_t desc;
    if (esp_ota_get_partition_description(p, &desc) != ESP_OK) { error = "Slot is empty"; return false; }
    if (SelfState::layoutOk() && !SelfState::storageDone()) {
        // Without it T-Boot does not know whose data is in the spiffs partition.
        error = "The stored data was not moved yet. Insert an SD card and restart T-Boot.";
        return false;
    }
    SelfState::confirm();  // T-Boot got this far, even if the 3 s are not over
    if (!SpiffsVault::prepareLaunch(slot, error)) return false;

    SlotStorage::markActive(slot);
    Settings::lastSlot = slot;
    Settings::save();

    esp_err_t err = esp_ota_set_boot_partition(p);
    if (err != ESP_OK) {
        error = String("Setting boot partition failed: ") + esp_err_to_name(err);
        return false;
    }
    // A soft restart does not power-cycle the card: leave it unmounted so the
    // firmware finds it idle (Meshtastic MUI reads its map tiles from it).
    SdCard::unmount();
    delay(100);
    esp_restart();
    return true;
}

bool erase(int slot, bool wipeData) {
    const esp_partition_t* p = partition(slot);
    if (!p) return false;
    bool ok = esp_partition_erase_range(p, 0, 0x10000) == ESP_OK;
    clearMeta(slot);
    if (wipeData) SlotStorage::wipeSlotData(slot);
    if (Settings::lastSlot == slot) {
        Settings::lastSlot = -1;
        Settings::save();
    }
    return ok;
}
}  // namespace BootManager
