#include "SelfState.h"

#include <Arduino.h>
#include <boot_state.h>
#include <esp_ota_ops.h>
#include <string.h>
#include <memory>

namespace {
constexpr auto kStateSubtype = static_cast<esp_partition_subtype_t>(0x40);
constexpr uint32_t kBootSector = 0;
constexpr uint32_t kMoveSector = BS_SECTOR;
constexpr uint32_t kMinFree = 8 * BS_RECORD;  // an update needs at most 5 records

const esp_partition_t* statePartition() {
    static const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kStateSubtype, "tbstate");
    return p;
}

bool scan(uint32_t sector, bs_state_t& st) {
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[BS_SECTOR]);
    const esp_partition_t* p = statePartition();
    if (!p || !buf || esp_partition_read(p, sector, buf.get(), BS_SECTOR) != ESP_OK) return false;
    bs_scan(buf.get(), &st);
    return true;
}

bool append(uint32_t sector, uint32_t offset, uint8_t type, uint8_t place) {
    uint8_t rec[BS_RECORD], back[BS_RECORD];
    if (offset >= BS_SECTOR) return false;
    bs_encode(type, place, rec);
    const esp_partition_t* p = statePartition();
    return esp_partition_write(p, sector + offset, rec, BS_RECORD) == ESP_OK &&
           esp_partition_read(p, sector + offset, back, BS_RECORD) == ESP_OK && memcmp(rec, back, BS_RECORD) == 0;
}

// Appends to the boot sector; starts it anew when less than `room` is free. A power loss right
// after the erase makes place 1 start, which is at worst the older version.
bool appendBoot(bs_state_t& st, uint8_t type, uint8_t place, uint32_t room) {
    if (BS_SECTOR - st.free_offset < room) {
        if (esp_partition_erase_range(statePartition(), kBootSector, BS_SECTOR) != ESP_OK) return false;
        if (!append(kBootSector, 0, BS_CONFIRM, st.active)) return false;
        st.free_offset = BS_RECORD;
    }
    return append(kBootSector, st.free_offset, type, place);
}
}  // namespace

namespace SelfState {
const esp_partition_t* partition(int place) {
    return esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, place == 2 ? ESP_PARTITION_SUBTYPE_APP_TEST : ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
}

bool layoutOk() { return statePartition() && partition(2); }

int place() {
    const esp_partition_t* run = esp_ota_get_running_partition();
    return run && run->subtype == ESP_PARTITION_SUBTYPE_APP_TEST ? 2 : 1;
}

int rejectedPlace() {
    bs_state_t st;
    return layoutOk() && scan(kBootSector, st) ? st.rejected : 0;
}

void confirm() {
    bs_state_t st;
    if (!layoutOk() || !scan(kBootSector, st)) return;
    if (st.active == place() && st.trial == 0) return;
    const bool ok = appendBoot(st, BS_CONFIRM, place(), BS_RECORD);
    Serial.printf("[tboot] place %d confirmed%s\n", place(), ok ? "" : ": FAILED");
}

bool startTrial(int target) {
    bs_state_t st;
    if (!layoutOk() || !scan(kBootSector, st)) return false;
    return appendBoot(st, BS_TRIAL, target, kMinFree);
}

bool storageDone() {
    bs_state_t st;
    return layoutOk() && scan(kMoveSector, st) && st.storage_done;
}

bool markStorageDone() {
    bs_state_t st;
    if (!layoutOk() || !scan(kMoveSector, st)) return false;
    return st.storage_done || append(kMoveSector, st.free_offset, BS_STORAGE_DONE, 0);
}

// Not esp_ota_set_boot_partition(factory): that fails while place 1 holds no valid image.
void clearOtadata() {
    const esp_partition_t* p =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
    if (!p) return;
    for (uint32_t off = 0; off < p->size; off += SPI_FLASH_SEC_SIZE) {
        uint32_t seq = 0;
        if (esp_partition_read(p, off, &seq, sizeof(seq)) != ESP_OK || seq != UINT32_MAX) {
            esp_partition_erase_range(p, 0, p->size);
            return;
        }
    }
}
}  // namespace SelfState
