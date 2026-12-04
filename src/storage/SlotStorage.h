#pragma once
#include <Arduino.h>

// Per-slot data isolation.
//
//  LittleFS layout (partition "storage"):
//     /system/          launcher-private (catalog cache, active_slot marker)
//     /slot0 .. /slot1  private data folder of each firmware slot
//     /shared/          data shared between all firmwares
//
// Before a slot is started, the launcher records the active slot both in
// /system/active_slot and in NVS (namespace "tboot", key "active"). Firmwares
// that cooperate (see lib/TBootApi) use it to pick their data folder and their
// NVS namespace "nvs_slotN".
namespace SlotStorage {
void ensureLayout();
String slotDir(int slot);
String nvsNamespace(int slot);
size_t slotDataBytes(int slot);
bool wipeSlotData(int slot);
void markActive(int slot);
}
