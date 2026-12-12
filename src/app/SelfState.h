#pragma once
#include <esp_partition.h>

// T-Boot exists twice in flash: place 1 ("factory") and place 2 ("tboot2"). An update goes into the
// inactive one and has to confirm that it works; the bootloader returns to the other place after three
// failed starts. The records are in the "tbstate" partition, see lib/BootState.
namespace SelfState {
// false on a device whose partition table is older than T-Boot 0.3.0 (only T-Boot was flashed).
bool layoutOk();
int place();                           // 1 or 2, the running T-Boot
const esp_partition_t* partition(int place);
int rejectedPlace();                   // place whose last update did not start, 0 = none

void confirm();                        // the running T-Boot works; does nothing if that is already recorded
bool startTrial(int place);            // the next start tries this place

bool storageDone();                    // the storage partition has its new size
bool markStorageDone();

void clearOtadata();                   // soft restarts lead to T-Boot, not to a slot
}  // namespace SelfState
