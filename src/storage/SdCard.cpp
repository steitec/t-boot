#include "SdCard.h"
#include <SD.h>
#include <SdPathRules.h>
#include <vector>
#include "config.h"
#include "hardware/Display.h"

namespace {
bool ready = false;
}

namespace SdCard {
bool mount() {
    SpiBus::Guard g;
    // SD.cardType() keeps reporting a card after it was pulled, so mount afresh
    // every time; the callers (file browser, vault) are not in a hot path.
    SD.end();
    ready = SD.begin(PIN_SD_CS, Display::spi(), SD_SPI_HZ);
    return ready;
}

void invalidate() { ready = false; }

void unmount() {
    SpiBus::Guard g;
    SD.end();
    ready = false;
}
}  // namespace SdCard

namespace {
constexpr size_t kBatch = 50;

std::string str(const String& s) { return std::string(s.c_str()); }
String arduino(const std::string& s) { return String(s.c_str()); }
}  // namespace

namespace SdCard {
bool removeTree(const String& path, Progress progress, String& error) {
    const sdpath::Verdict v = sdpath::checkDelete(str(path));
    if (v != sdpath::Verdict::Ok) {
        error = sdpath::message(v);
        return false;
    }
    const String root = arduino(sdpath::normalize(str(path)));
    uint32_t removed = 0;
    {
        SpiBus::Guard g;
        File f = SD.open(root);
        if (!f) {
            error = "Not found: " + root;
            return false;
        }
        const bool dir = f.isDirectory();
        f.close();
        if (!dir) {
            if (!SD.remove(root)) {
                error = "Delete failed at " + root;
                return false;
            }
            removed = 1;
        }
    }
    if (removed) {
        if (progress) progress(removed);
        return true;
    }

    // Depth first without recursion: take up to kBatch files of the deepest
    // folder, delete them, descend into the first subfolder found, and remove
    // a folder once it is empty. Names are collected before deleting, because
    // deleting while a FAT directory is being read skips entries.
    std::vector<String> stack{root};
    while (!stack.empty()) {
        const String dir = stack.back();
        std::vector<String> files;
        String subdir;
        bool ok = true;
        {
            SpiBus::Guard g;
            File d = SD.open(dir);
            if (!d || !d.isDirectory()) {
                ok = false;
            } else {
                for (File f = d.openNextFile(); f && files.size() < kBatch; f = d.openNextFile()) {
                    const String child = arduino(sdpath::join(str(dir), sdpath::baseName(f.name())));
                    if (f.isDirectory()) {
                        subdir = child;
                        break;
                    }
                    files.push_back(child);
                }
                d.close();
            }
            for (const String& f : files) {
                if (!SD.remove(f)) {
                    error = "Delete failed at " + f;
                    return false;
                }
            }
            if (ok && files.empty() && subdir.isEmpty()) {
                if (!SD.rmdir(dir)) {
                    error = "Delete failed at " + dir;
                    return false;
                }
                stack.pop_back();
                ++removed;
            }
        }
        if (!ok) {
            error = "Delete failed at " + dir;
            return false;
        }
        removed += files.size();
        if (!subdir.isEmpty()) stack.push_back(subdir);
        if (progress && !files.empty() && !progress(removed)) {
            error = "Cancelled";
            return false;
        }
    }
    if (progress) progress(removed);
    return true;
}

bool move(const String& src, const String& destDir, String& error) {
    const sdpath::Verdict v = sdpath::checkMove(str(src), str(destDir));
    if (v != sdpath::Verdict::Ok) {
        error = sdpath::message(v);
        return false;
    }
    const String from = arduino(sdpath::normalize(str(src)));
    const String to = arduino(sdpath::join(str(destDir), sdpath::baseName(str(src))));
    SpiBus::Guard g;
    if (SD.exists(to)) {
        error = arduino(sdpath::baseName(str(src))) + " already exists here";
        return false;
    }
    if (!SD.rename(from, to)) {
        error = "Move failed";
        return false;
    }
    return true;
}
}  // namespace SdCard
