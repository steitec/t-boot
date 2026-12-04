#include "FirmwareInstaller.h"
#include <HTTPClient.h>
#include <SD.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <memory>
#include "app/BootManager.h"
#include "hardware/Display.h"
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

// Abstract byte source (SD file or HTTP stream).
struct Reader {
    virtual ~Reader() = default;
    virtual int read(uint8_t* buf, size_t len) = 0;   // <0 error, 0 EOF
    virtual uint32_t size() = 0;                      // 0 = unknown
};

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

struct HttpReader : Reader {
    WiFiClientSecure tls;
    WiFiClient plain;
    HTTPClient http;
    WiFiClient* stream = nullptr;
    int32_t len = -1;
    uint32_t got = 0;
    String error;
    bool open(const String& url) {
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        http.setTimeout(20000);
        bool ok;
        if (url.startsWith("https://")) {
            tls.setInsecure();  // integrity is verified with sha256 below
            ok = http.begin(tls, url);
        } else {
            ok = http.begin(plain, url);
        }
        if (!ok) { error = "Invalid URL"; return false; }
        int code = http.GET();
        if (code != HTTP_CODE_OK) { error = String("HTTP ") + code; return false; }
        len = http.getSize();
        stream = http.getStreamPtr();
        return true;
    }
    ~HttpReader() override { http.end(); }
    int read(uint8_t* buf, size_t want) override {
        if (len >= 0 && got >= static_cast<uint32_t>(len)) return 0;
        uint32_t start = millis();
        while (true) {
            size_t avail = stream->available();
            if (avail) {
                int n = stream->readBytes(buf, std::min(avail, want));
                got += n;
                return n;
            }
            if (!http.connected()) return len < 0 ? 0 : -1;
            if (millis() - start > 20000) return -1;
            delay(2);
        }
    }
    uint32_t size() override { return len > 0 ? len : 0; }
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

    setMsg("Preparing slot...");
    esp_ota_handle_t ota = 0;
    esp_err_t e = esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &ota);
    if (e != ESP_OK) { error = String("esp_ota_begin: ") + esp_err_to_name(e); mbedtls_sha256_free(&sha); return false; }

    uint32_t written = 0;
    auto fail = [&](const String& m) {
        esp_ota_abort(ota);
        mbedtls_sha256_free(&sha);
        error = m;
        return false;
    };
    auto write = [&](const uint8_t* d, size_t n) -> bool {
        if (written + n > part->size) return false;
        if (esp_ota_write(ota, d, n) != ESP_OK) return false;
        written += n;
        return true;
    };

    if (!merged && !write(head, headLen)) return fail("Flash write failed");

    setMsg(merged ? "Writing app (merged image)..." : "Writing...");
    bool firstAppChunk = merged;
    while (true) {
        int n = reader->read(chunk, kChunk);
        if (n < 0) return fail("Read error / connection lost");
        if (n == 0) break;
        mbedtls_sha256_update(&sha, chunk, n);
        done += n;
        if (firstAppChunk) {
            if (chunk[0] != ESP_IMAGE_HEADER_MAGIC) return fail("Merged image: no app at 0x10000");
            firstAppChunk = false;
        }
        if (!write(chunk, n)) return fail("Flash write failed / image too large");
    }
    if (written == 0) return fail("No app data in image");

    uint8_t digest[32];
    mbedtls_sha256_finish(&sha, digest);
    mbedtls_sha256_free(&sha);
    if (!current.sha256.isEmpty()) {
        String want = current.sha256;
        want.toLowerCase();
        if (toHex(digest, 32) != want) {
            esp_ota_abort(ota);
            error = "SHA256 mismatch - image rejected";
            return false;
        }
    }

    setMsg("Verifying...");
    e = esp_ota_end(ota);  // validates the image
    if (e != ESP_OK) { error = String("Image invalid: ") + esp_err_to_name(e); return false; }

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
