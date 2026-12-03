#pragma once
#include <Arduino.h>
#include <FS.h>

namespace LittleFSManager {
bool begin();          // mounts the "storage" partition (formats on first use)
bool mounted();
fs::FS& fs();
size_t totalBytes();
size_t usedBytes();
size_t dirSize(const String& path);       // recursive
bool removeRecursive(const String& path);
bool format();
}
