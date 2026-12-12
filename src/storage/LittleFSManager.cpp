#include "LittleFSManager.h"
#include <LittleFS.h>
#include "config.h"

namespace {
bool isMounted = false;
}

namespace LittleFSManager {
bool begin() {
    // Never format here: "storage" is smaller since layout 2, and its old content has to be moved first.
    isMounted = LittleFS.begin(false, STORAGE_MOUNT, 10, STORAGE_LABEL);
    return isMounted;
}
bool mounted() { return isMounted; }
fs::FS& fs() { return LittleFS; }
size_t totalBytes() { return isMounted ? LittleFS.totalBytes() : 0; }
size_t usedBytes() { return isMounted ? LittleFS.usedBytes() : 0; }

size_t dirSize(const String& path) {
    if (!isMounted) return 0;
    File dir = LittleFS.open(path);
    if (!dir || !dir.isDirectory()) return 0;
    size_t total = 0;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        String child = path + "/" + f.name();
        if (f.isDirectory()) total += dirSize(child);
        else total += f.size();
    }
    return total;
}

bool removeRecursive(const String& path) {
    if (!isMounted) return false;
    File dir = LittleFS.open(path);
    if (!dir) return true;
    if (!dir.isDirectory()) {
        dir.close();
        return LittleFS.remove(path);
    }
    std::vector<String> children;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) children.push_back(path + "/" + f.name());
    dir.close();
    for (auto& c : children) removeRecursive(c);
    return LittleFS.rmdir(path);
}

bool format() {
    LittleFS.end();
    bool ok = LittleFS.format();
    begin();
    return ok;
}
}  // namespace LittleFSManager
