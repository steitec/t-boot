#pragma once
#include <Arduino.h>

// Keeps the data of the "spiffs" partition apart per slot.
//
// Unmodified firmwares (e.g. Meshtastic) keep their LittleFS in the partition
// labelled "spiffs". It belongs to one slot at a time. Before another slot is
// started, the owner's data is saved to the SD card (/tboot/spiffs/slotN.bin)
// and the target's backup is written back. The state lives on T-Boot's own
// "storage" partition, because firmwares may erase all of NVS (Meshtastic's
// factory reset does). The rules are in lib/SpiffsVaultPlan.
namespace SpiffsVault {
// Called once at start-up after LittleFS is mounted. Saves the owner's data if
// it ran since the last backup and an SD card is present. `announce` is called
// before a backup starts (to show a hint). Returns false only on a failed backup.
bool bootBackup(void (*announce)(int slot) = nullptr);
// Called before a slot is started. On false, `error` holds a message for the
// user and the slot must not be started.
bool prepareLaunch(int slot, String& error);
// Deletes the slot's backup and, if the slot owns the partition, erases it.
void wipe(int slot);
// Erases the partition and forgets all backups (after "Format storage").
void reset();
}
