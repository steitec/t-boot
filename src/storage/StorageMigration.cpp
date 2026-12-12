#include "StorageMigration.h"

#include <LittleFS.h>
#include <SD.h>
#include <StorageArchive.h>
#include <esp_flash.h>
#include <esp_partition.h>
#include <lfsro.h>
#include <mbedtls/sha256.h>
#include <algorithm>
#include <memory>
#include <new>

#include "SdCard.h"
#include "app/SelfState.h"
#include "config.h"
#include "hardware/Display.h"

using storagearchive::Entry;

namespace {
constexpr uint32_t kBlock = 4096;
constexpr uint32_t kOldSize = 0x360000;  // "storage" in layout 1, same start
const char kSdFile[] = "/tboot/storage-backup.bin";
const char kSdKept[] = "/tboot/storage-backup-old.bin";
using Bytes = std::vector<uint8_t>;

const esp_partition_t* storage() {
    return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, STORAGE_LABEL);
}

void sha256(const uint8_t* d, size_t n, uint8_t out[32]) { mbedtls_sha256(d, n, out, 0); }

// --- old file system ---------------------------------------------------------------
int lfsRead(const struct lfsro_config* c, lfsro_block_t block, lfsro_off_t off, void* buf, lfsro_size_t size) {
    const uint32_t base = *static_cast<const uint32_t*>(c->context);
    return esp_flash_read(nullptr, buf, base + block * kBlock + off, size) == ESP_OK ? 0 : LFS_ERR_IO;
}

struct OldFs {
    uint32_t base;
    lfsro_config cfg{};
    lfsro_t fs{};
    bool ok = false;
    OldFs(uint32_t address, uint32_t size) : base(address) {
        cfg.context = &base;
        cfg.read = lfsRead;
        cfg.read_size = cfg.prog_size = 128;
        cfg.block_size = kBlock;
        cfg.block_count = size / kBlock;
        cfg.block_cycles = 512;
        cfg.cache_size = 512;
        cfg.lookahead_size = 128;
        ok = lfsro_mount(&fs, &cfg) == 0;
    }
    ~OldFs() {
        if (ok) lfsro_unmount(&fs);
    }
    OldFs(const OldFs&) = delete;
    OldFs& operator=(const OldFs&) = delete;

    bool readTree(const std::string& dir, std::vector<Entry>& out) {
        lfsro_dir_t d;
        if (lfsro_dir_open(&fs, &d, dir.empty() ? "/" : dir.c_str()) != 0) return false;
        std::vector<std::string> sub;
        lfsro_info info;
        int r;
        bool good = true;
        while (good && (r = lfsro_dir_read(&fs, &d, &info)) > 0) {
            const std::string name = info.name;
            if (name == "." || name == "..") continue;
            Entry e;
            e.path = dir + "/" + name;
            e.dir = info.type == LFS_TYPE_DIR;
            if (e.dir) sub.push_back(e.path);
            else good = readFile(e.path, info.size, e.data);
            out.push_back(std::move(e));
        }
        lfsro_dir_close(&fs, &d);
        if (!good || r < 0) return false;
        for (const auto& s : sub)
            if (!readTree(s, out)) return false;
        return true;
    }
    bool readFile(const std::string& path, size_t size, Bytes& data) {
        lfsro_file_t f;
        if (lfsro_file_open(&fs, &f, path.c_str(), LFS_O_RDONLY) != 0) return false;
        data.resize(size);
        const bool good = size == 0 || lfsro_file_read(&fs, &f, data.data(), size) == static_cast<lfsro_ssize_t>(size);
        lfsro_file_close(&fs, &f);
        return good;
    }
    bool usedBlocks(std::vector<bool>& used) {
        used.assign(cfg.block_count, false);
        return lfsro_fs_traverse(
                   &fs,
                   [](void* ctx, lfsro_block_t b) {
                       auto& u = *static_cast<std::vector<bool>*>(ctx);
                       if (b < u.size()) u[b] = true;
                       return 0;
                   },
                   &used) == 0;
    }
};

// --- archive in the "tboot2" area --------------------------------------------------
bool findFlashArchive(const esp_partition_t* area, uint32_t& offset, std::vector<Entry>& entries) {
    for (offset = 0; offset < area->size; offset += kBlock) {
        uint8_t head[storagearchive::kHeader];
        if (esp_partition_read(area, offset, head, sizeof(head)) != ESP_OK) continue;
        const size_t size = storagearchive::archiveSize(head, sizeof(head));
        if (size == 0 || size > area->size - offset) continue;
        Bytes a(size);
        if (esp_partition_read(area, offset, a.data(), size) == ESP_OK &&
            storagearchive::unpack(a.data(), size, sha256, entries))
            return true;
    }
    return false;
}

bool writeFlashArchive(const esp_partition_t* area, uint32_t offset, const Bytes& a) {
    const uint32_t len = (a.size() + kBlock - 1) / kBlock * kBlock;
    if (esp_partition_erase_range(area, offset, len) != ESP_OK) return false;
    Bytes padded(a);
    padded.resize((a.size() + 3) & ~size_t(3), 0xFF);
    if (esp_partition_write(area, offset, padded.data(), padded.size()) != ESP_OK) return false;
    Bytes back(padded.size());
    return esp_partition_read(area, offset, back.data(), back.size()) == ESP_OK && back == padded;
}

// --- archive on the SD card --------------------------------------------------------
bool readSd(Bytes& a) {
    SpiBus::Guard g;
    if (!SD.exists(kSdFile)) return false;
    File f = SD.open(kSdFile, FILE_READ);
    if (!f) return false;
    a.resize(f.size());
    const bool ok = f.read(a.data(), a.size()) == a.size();
    f.close();
    return ok;
}

bool writeSdArchive(const Bytes& a) {
    if (!SdCard::mount()) return false;
    {
        SpiBus::Guard g;
        SD.mkdir("/tboot");
        File f = SD.open(kSdFile, FILE_WRITE);
        if (!f) return false;
        const bool ok = f.write(a.data(), a.size()) == a.size();
        f.close();
        if (!ok) {
            SD.remove(kSdFile);
            return false;
        }
    }
    Bytes back;
    return readSd(back) && back == a;
}

// --- new file system ---------------------------------------------------------------
bool sameFile(const Entry& e) {
    File f = LittleFS.open(e.path.c_str(), "r");
    if (!f) return false;
    if (e.dir) return f.isDirectory();
    if (f.isDirectory() || f.size() != e.data.size()) return false;
    Bytes back(e.data.size());
    return back.empty() || (f.read(back.data(), back.size()) == back.size() && back == e.data);
}

bool writeEntry(const Entry& e) {
    if (e.dir) {
        if (!LittleFS.exists(e.path.c_str())) LittleFS.mkdir(e.path.c_str());
    } else {
        File f = LittleFS.open(e.path.c_str(), "w", true);
        if (!f) return false;
        if (!e.data.empty() && f.write(e.data.data(), e.data.size()) != e.data.size()) return false;
        f.close();
    }
    return sameFile(e);
}

bool formatNew(const esp_partition_t* p) {
    // Both superblocks at once, so that the old file system is gone for good.
    return esp_partition_erase_range(p, 0, 2 * kBlock) == ESP_OK &&
           LittleFS.begin(true, STORAGE_MOUNT, 10, STORAGE_LABEL);
}

// `lost` collects what could not be written.
bool restore(const esp_partition_t* p, std::vector<Entry>& entries, std::vector<std::string>& lost) {
    if (!formatNew(p)) return false;
    // Folders come before their content in the archive, and a stable sort keeps that.
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return storagearchive::restoreRank(a.path) < storagearchive::restoreRank(b.path);
    });
    for (const auto& e : entries)
        if (!writeEntry(e)) {
            if (!e.dir) LittleFS.remove(e.path.c_str());
            lost.push_back(e.path);
        }
    LittleFS.end();
    return true;
}

StorageMigration::Result move(String& detail, void (*announce)()) {
    using StorageMigration::Result;
    const esp_partition_t* st = storage();
    const esp_partition_t* area = SelfState::partition(2);
    if (!st || !area || area->address != st->address + st->size) {
        detail = "Unexpected partition table";
        return Result::Failed;
    }

    std::vector<Entry> entries;
    uint32_t flashAt = 0;
    bool inFlash = findFlashArchive(area, flashAt, entries);
    bool onSd = false;
    if (!inFlash) {
        Bytes a;
        onSd = SdCard::mount() && readSd(a) && storagearchive::unpack(a.data(), a.size(), sha256, entries);
    }
    const bool resumed = inFlash || onSd;
    if (resumed) Serial.printf("[storage] archive found (%s)\n", inFlash ? "flash" : "SD");

    std::vector<bool> used;
    if (!resumed) {
        OldFs old(st->address, kOldSize);
        if (!old.ok) {
            // Already the new size (T-Boot was installed again), or nothing readable: start empty.
            bool current;
            { current = OldFs(st->address, st->size).ok; }
            if (!current) {
                if (!formatNew(st)) {
                    detail = "Formatting the storage failed";
                    return Result::Failed;
                }
                LittleFS.end();
            }
            Serial.printf("[storage] %s\n", current ? "has the new size" : "formatted");
            return Result::Done;
        }
        if (!old.readTree("", entries) || !old.usedBlocks(used)) {
            detail = "Reading the old storage failed";
            return Result::Failed;
        }
    }
    if (announce) announce();
    Serial.printf("[storage] moving %u entries\n", static_cast<unsigned>(entries.size()));

    const bool fits = storagearchive::blocksNeeded(entries, kBlock) <= st->size / kBlock * 9 / 10;
    if (!resumed || (!fits && !onSd)) {
        const Bytes a = storagearchive::pack(entries, sha256);
        if (!resumed && fits) {
            const int first = st->size / kBlock;
            const int at = storagearchive::findFreeRun(used, first, used.size(), (a.size() + kBlock - 1) / kBlock);
            if (at >= 0) {
                flashAt = (at - first) * kBlock;
                inFlash = writeFlashArchive(area, flashAt, a);
            }
        }
        // Without room in flash, or if files will be left out, the archive has to be on the card.
        if (!inFlash || !fits) onSd = writeSdArchive(a);
        if (!onSd && (!inFlash || !fits)) return Result::NeedSd;
    }
    Serial.printf("[storage] archive in %s\n", onSd ? "SD" : "flash");

    std::vector<std::string> lost;
    if (!restore(st, entries, lost)) {
        detail = "Formatting the storage failed";
        return Result::Failed;
    }
    for (const auto& l : lost) detail += String(detail.isEmpty() ? "" : ", ") + l.c_str();
    if (!lost.empty() && !onSd) return Result::Failed;  // the archive stays, next start tries again
    // Before the record: an archive left behind could bring back old files after a new installation.
    // Without archive and record the next start finds the file system in its new size and is done.
    if (inFlash) esp_partition_erase_range(area, flashAt, kBlock);
    if (!SelfState::markStorageDone()) {
        detail = "Cannot record the move";
        return Result::Failed;
    }
    if (onSd) {
        SpiBus::Guard g;
        SD.remove(kSdKept);
        SD.rename(kSdFile, kSdKept);
    }
    Serial.printf("[storage] moved, %u lost\n", static_cast<unsigned>(lost.size()));
    return lost.empty() ? Result::Done : Result::Partial;
}
}  // namespace

namespace StorageMigration {
Result run(String& detail, void (*announce)()) {
    detail = "";
    if (!SelfState::layoutOk() || SelfState::storageDone()) return Result::Done;
    Result r;
    try {
        r = move(detail, announce);
    } catch (const std::bad_alloc&) {
        detail = "Not enough memory";
        r = Result::Failed;
    }
    if (r == Result::Done) SelfState::markStorageDone();
    if (r != Result::Done) Serial.printf("[storage] result %d %s\n", static_cast<int>(r), detail.c_str());
    return r;
}
}  // namespace StorageMigration
