#pragma once
#include <Arduino.h>
#include <functional>

// SD card on the shared SPI bus. Callers of SD.* hold SpiBus::Guard themselves.
namespace SdCard {
bool mount();       // (re-)mounts the card; false if none is inserted
void invalidate();  // forget the mount, next mount() starts over
void unmount();     // closes the card cleanly, e.g. before a firmware starts

// File operations of the SD browser. Both refuse what the path rules forbid
// (root, T-Boot's /tboot folder) and take the SPI bus themselves.
using Progress = std::function<bool(uint32_t removed)>;  // false cancels
// Deletes a file or a folder with everything in it. `progress` is called every
// 50 removed entries and at the end, outside the bus lock.
bool removeTree(const String& path, Progress progress, String& error);
// Moves a file or folder into `destDir` (rename on the same card).
bool move(const String& src, const String& destDir, String& error);
}  // namespace SdCard
