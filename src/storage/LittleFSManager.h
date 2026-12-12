#pragma once
#include <Arduino.h>
#include <FS.h>

namespace LittleFSManager {
// Mounts the "storage" partition. Call after StorageMigration::run(), which formats it on the first
// start; a partition whose files still have to be moved is not mounted.
bool begin();
bool mounted();
fs::FS& fs();
size_t totalBytes();
size_t usedBytes();
size_t dirSize(const String& path);       // recursive
bool removeRecursive(const String& path);
bool format();
}
