#pragma once
#include <Arduino.h>

// "storage" became smaller in partition layout 2 (T-Boot 0.3.0) to make room for "tboot2". LittleFS
// cannot shrink, so the files are packed into an archive, the partition is formatted and the files are
// written back. The archive lies in the future "tboot2" area (on blocks the old file system does not
// use) or on the SD card; after a power loss it is found again and the rest is repeated.
namespace StorageMigration {
enum class Result {
    Done,     // "storage" is ready (moved now or earlier, or the device still has layout 1)
    Partial,  // ready, but not everything fitted: `detail` names the files, all are on the SD card
    NeedSd,   // nothing changed: there is no room for the archive, an SD card is needed
    Failed,   // `detail` says why; repeated at the next start
};
// Call before LittleFSManager::begin(). `announce` is called before something is moved.
Result run(String& detail, void (*announce)() = nullptr);
}  // namespace StorageMigration
