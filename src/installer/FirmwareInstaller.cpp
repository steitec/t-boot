#include "FirmwareInstaller.h"
#include <SD.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <memory>
#include "PartitionFlash.h"
#include "app/BootManager.h"
#include "hardware/Display.h"
#include "net/HttpReader.h"
#include "storage/SlotStorage.h"

namespace {
using namespace FirmwareInstaller;

volatile State st = State::Idle;
volatile uint32_t done = 0;
volatile uint32_t total = 0;
String msg;
Job current;
SemaphoreHandle_t msgLock = xSemaphoreCreateMutex();

void setMsg(const String& m) {
    xSemaphoreTake(msgLock, portMAX_DELAY);
    msg = m;
    xSemaphoreGive(msgLock);
}

constexpr uint32_t kMergedAppOffset = 0x10000;
constexpr uint32_t kPartTableOffset = 0x8000;
constexpr size_t kChunk = 4096;

struct SdReader : Reader {
    File f;
    explicit SdReader(const String& path) {
        SpiBus::Guard g;
        f = SD.open(path, FILE_READ);
    }
    ~SdReader() override {
        SpiBus::Guard g;
        if (f) f.close();
    }
    bool ok() { return static_cast<bool>(f); }
    int read(uint8_t* buf, size_t len) override {
        SpiBus::Guard g;
        return f.read(buf, len);
    }
    uint32_t size() override { return f.size(); }
};

// Read until buf is full or EOF.
int readFull(Reader& r, uint8_t* buf, size_t len) {
    size_t have = 0;
    while (have < len) {
        int n = r.read(buf + have, std::min(kChunk, len - have));
        if (n < 0) return -1;
        if (n == 0) break;
        have += n;
    }
    return static_cast<int>(have);
}

String toHex(const uint8_t* d, size_t n) {
    static const char* hex = "0123456789abcdef";
    String s;
    s.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        s += hex[d[i] >> 4];
        s += hex[d[i] & 15];
    }
    return s;
}

bool run(String& error) {
    const esp_partition_t* part = BootManager::partition(current.slot);
    if (!part) { error = "Slot partition not found"; return false; }

    std::unique_ptr<Reader> reader;
    setMsg("Opening source...");
    if (current.source == Source::SdCard) {
        auto* r = new SdReader(current.location);
        reader.reset(r);
        if (!r->ok()) { error = "Cannot open file on SD card"; return false; }
    } else {
        auto* r = new HttpReader();
        reader.reset(r);
        if (!r->open(current.location)) { error = "Download failed: " + r->error; return false; }
    }
    total = reader->size();

    // Buffer the first 64 KB to detect a merged image.
    uint8_t* head = static_cast<uint8_t*>(heap_caps_malloc(kMergedAppOffset, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!head) head = static_cast<uint8_t*>(malloc(kMergedAppOffset));
    if (!head) { error = "Out of memory"; return false; }
    std::unique_ptr<uint8_t, void (*)(void*)> headGuard(head, free);
    uint8_t* chunk = head;  // reused once the header was processed

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);

    int headLen = readFull(*reader, head, kMergedAppOffset);
    if (headLen <= 0) { error = "Read error"; mbedtls_sha256_free(&sha); return false; }
    mbedtls_sha256_update(&sha, head, headLen);
    done = headLen;
    if (head[0] != ESP_IMAGE_HEADER_MAGIC) { error = "Not an ESP32 firmware image"; mbedtls_sha256_free(&sha); return false; }

    bool merged = headLen == static_cast<int>(kMergedAppOffset) && head[kPartTableOffset] == 0xAA &&
                  head[kPartTableOffset + 1] == 0x50;
    if (merged && total && total - kMergedAppOffset > part->size) {
        error = "Image is larger than the slot"; mbedtls_sha256_free(&sha); return false;
    }
    if (!merged && total > part->size) { error = "Image is larger than the slot"; mbedtls_sha256_free(&sha); return false; }

    // Merged image: read the start of the app before the old content of the slot is erased.
    int n = headLen;
    if (merged) {
        n = readFull(*reader, chunk, kChunk);
        if (n > 0) {
            mbedtls_sha256_update(&sha, chunk, n);
            done += n;
        }
        if (n < 0) error = "Read error / connection lost";
        else if (n == 0 || chunk[0] != ESP_IMAGE_HEADER_MAGIC) error = "Merged image: no app at 0x10000";
        if (!error.isEmpty()) { mbedtls_sha256_free(&sha); return false; }
    }

    setMsg("Preparing slot...");
    PartitionWriter writer(PartitionFlash{part});  // the slot is empty from here until finish()
    uint32_t written = 0;
    auto fail = [&](const String& m) {
        mbedtls_sha256_free(&sha);
        error = m + ". Slot " + (current.slot + 1) + " is now empty.";
        return false;
    };
    auto write = [&](uint8_t* d, uint32_t len) -> bool {
        for (uint32_t off = 0; off < len; off += kChunk) {
            const uint32_t part = std::min<uint32_t>(kChunk, len - off);
            const uint32_t padded = (part + 3) & ~3u;  // only the last piece can be uneven
            for (uint32_t i = part; i < padded; ++i) d[off + i] = 0xFF;
            if (!writer.write(d + off, padded)) return false;
            written += part;
        }
        return true;
    };

    setMsg(merged ? "Writing app (merged image)..." : "Writing...");
    while (n > 0) {
        if (!write(chunk, n)) return fail("Flash write failed / image too large");
        n = readFull(*reader, chunk, kChunk);
        if (n < 0) return fail("Read error / connection lost");
        if (n > 0) mbedtls_sha256_update(&sha, chunk, n);
        done += n;
    }

    uint8_t digest[32];
    mbedtls_sha256_finish(&sha, digest);
    if (!current.sha256.isEmpty()) {
        String want = current.sha256;
        want.toLowerCase();
        if (toHex(digest, 32) != want) return fail("SHA256 mismatch - image rejected");
    }

    setMsg("Verifying...");
    if (!writer.finish()) return fail("Image invalid");
    mbedtls_sha256_free(&sha);

    String name = current.name;
    String version = current.version;
    esp_app_desc_t desc;
    if (esp_ota_get_partition_description(part, &desc) == ESP_OK) {
        if (name.isEmpty()) name = desc.project_name;
        if (version.isEmpty()) version = desc.version;
    }
    BootManager::saveMeta(current.slot, name, version, current.catalogId, written, toHex(digest, 32));
    return true;
}

void task(void*) {
    String error;
    if (run(error)) {
        setMsg("Installed successfully");
        st = State::Done;
    } else {
        setMsg(error);
        st = State::Error;
    }
    vTaskDelete(nullptr);
}
}  // namespace

namespace FirmwareInstaller {
bool start(const Job& job) {
    if (st == State::Running) return false;
    current = job;
    done = 0;
    total = 0;
    setMsg("Starting...");
    st = State::Running;
    xTaskCreatePinnedToCore(task, "installer", 16384, nullptr, 1, nullptr, 0);
    return true;
}
State state() { return st; }
uint32_t bytesDone() { return done; }
uint32_t bytesTotal() { return total; }
String message() {
    xSemaphoreTake(msgLock, portMAX_DELAY);
    String m = msg;
    xSemaphoreGive(msgLock);
    return m;
}
int slot() { return current.slot; }
void reset() {
    if (st != State::Running) st = State::Idle;
}
}  // namespace FirmwareInstaller
