#pragma once
#include <Arduino.h>
#include <esp_partition.h>

struct SlotInfo {
    int index = -1;
    const esp_partition_t* part = nullptr;
    bool valid = false;        // contains a bootable app image
    String name;               // display name (catalog name or app project name)
    String version;
    String catalogId;          // id in the online catalog (for updates)
    uint32_t imageSize = 0;    // bytes used in the slot
    uint32_t slotSize = 0;     // partition size
};

// Slot management + boot pointer (otadata).
namespace BootManager {
const esp_partition_t* partition(int slot);
SlotInfo info(int slot);
// fileSha256: hex digest of the installed file (empty if unknown), used to find the slot in the catalog.
void saveMeta(int slot, const String& name, const String& version, const String& catalogId, uint32_t size,
              const String& fileSha256 = "");
void clearMeta(int slot);
// Takes name, version and id from the catalog for slots installed outside the catalog (SD card, esptool)
// whose image matches a catalog entry by sha256. An image without a match is checked again only with
// force (after a fresh catalog download).
void identifyFromCatalog(bool force);
// Sets the boot pointer to the slot and restarts. Only returns on error.
bool launch(int slot, String& error);
// Invalidates the slot image (erases the first sector) and its metadata.
bool erase(int slot, bool wipeData);
}
