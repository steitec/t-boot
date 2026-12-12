#include "SelfUpdater.h"

#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <string.h>
#include <memory>

#include "app/SelfState.h"
#include "net/HttpReader.h"
#include "net/UpdateCheck.h"
#include "net/UpdateSignature.h"

namespace {
using SelfUpdater::State;

constexpr uint32_t kSector = 4096;
constexpr uint32_t kEraseStep = 65536;

volatile State st = State::Idle;
volatile uint32_t done = 0, total = 0;
String msg;
SemaphoreHandle_t msgLock = xSemaphoreCreateMutex();
updateinfo::Info job;

void setMsg(const String& m) {
    xSemaphoreTake(msgLock, portMAX_DELAY);
    msg = m;
    xSemaphoreGive(msgLock);
}

// Sequential writer that holds back the first sector until finish().
class PlaceWriter {
public:
    explicit PlaceWriter(const esp_partition_t* p) : part_(p), first_(new (std::nothrow) uint8_t[kSector]) {
        // At once, so that the place is recognisably empty from now on.
        ok_ = first_ && esp_partition_erase_range(part_, 0, kEraseStep) == ESP_OK;
        erased_ = kEraseStep;
    }
    // `len` is a whole sector except for the last call.
    bool write(const uint8_t* d, uint32_t len) {
        if (!ok_ || pos_ + len > part_->size) return ok_ = false;
        while (pos_ + len > erased_) {
            if (esp_partition_erase_range(part_, erased_, kEraseStep) != ESP_OK) return ok_ = false;
            erased_ += kEraseStep;
        }
        if (pos_ == 0) {
            memset(first_.get(), 0xFF, kSector);
            memcpy(first_.get(), d, len);
        } else if (esp_partition_write(part_, pos_, d, len) != ESP_OK) {
            return ok_ = false;
        }
        pos_ += len;
        return true;
    }
    bool finish() {
        if (!ok_ || esp_partition_write(part_, 0, first_.get(), kSector) != ESP_OK) return false;
        esp_image_metadata_t meta;
        const esp_partition_pos_t pos = {part_->address, part_->size};
        if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) == ESP_OK) return true;
        esp_partition_erase_range(part_, 0, kSector);
        return false;
    }

private:
    const esp_partition_t* part_;
    std::unique_ptr<uint8_t[]> first_;
    uint32_t pos_ = 0, erased_ = 0;
    bool ok_ = false;
};

const esp_partition_t* inactive() { return SelfState::partition(3 - SelfState::place()); }

bool copyRunning(const esp_partition_t* to) {
    const esp_partition_t* from = esp_ota_get_running_partition();
    esp_image_metadata_t meta;
    const esp_partition_pos_t pos = {from->address, from->size};
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[kSector]);
    if (!buf || esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK) return false;
    PlaceWriter w(to);
    for (uint32_t off = 0; off < meta.image_len; off += kSector) {
        const uint32_t n = std::min(kSector, (meta.image_len - off + 3) & ~3u);
        if (esp_partition_read(from, off, buf.get(), n) != ESP_OK || !w.write(buf.get(), n)) return false;
    }
    return w.finish();
}

// Fills `buf` up to a whole sector; < 0 on error, 0 at the end.
int readSector(Reader& r, uint8_t* buf) {
    uint32_t have = 0;
    while (have < kSector) {
        const int n = r.read(buf + have, kSector - have);
        if (n < 0) return n;
        if (n == 0) break;
        have += n;
    }
    return have;
}

String download(const esp_partition_t* to) {
    HttpReader r;
    if (!r.open(job.url.c_str())) return "Download failed: " + r.error;
    if (r.size() && r.size() != job.size) return "Download has the wrong size";
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[kSector]);
    if (!buf) return "Not enough memory";

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts_ret(&sha, 0);
    String error;
    PlaceWriter w(to);
    while (error.isEmpty() && done < job.size) {
        const int n = readSector(r, buf.get());
        if (n <= 0) error = "Connection lost";
        else if (done + n > job.size) error = "Download has the wrong size";
        else {
            mbedtls_sha256_update_ret(&sha, buf.get(), n);
            const uint32_t padded = (n + 3) & ~3u;
            for (uint32_t i = n; i < padded; ++i) buf[i] = 0xFF;
            if (!w.write(buf.get(), padded)) error = "Writing failed";
            done = done + n;
        }
    }
    uint8_t digest[32];
    mbedtls_sha256_finish_ret(&sha, digest);
    mbedtls_sha256_free(&sha);
    if (!error.isEmpty()) return error;
    char hex[65];
    for (int i = 0; i < 32; ++i) snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    if (job.sha256 != hex) return "Checksum mismatch - update rejected";
    setMsg("Verifying...");
    return w.finish() ? "" : "Image invalid - update rejected";
}

void task(void*) {
    const esp_partition_t* to = inactive();
    const String error = download(to);
    if (error.isEmpty()) {
        setMsg("Ready");
        Serial.println("[update] written and verified");
        st = State::Ready;
    } else {
        Serial.printf("[update] %s\n", error.c_str());
        uint8_t first = 0;
        if (esp_partition_read(to, 0, &first, 1) == ESP_OK && first != ESP_IMAGE_HEADER_MAGIC) {
            setMsg("Restoring the reserve copy...");
            Serial.printf("[update] reserve copy %s\n", copyRunning(to) ? "restored" : "FAILED");
        }
        setMsg(error);
        st = State::Error;
    }
    vTaskDelete(nullptr);
}
}  // namespace

namespace SelfUpdater {
bool start(const updateinfo::Info& info) {
    if (st == State::Running || st == State::Ready || !SelfState::storageDone() || !inactive() ||
        info.layout != updateinfo::kLayout || info.size > inactive()->size || !updateSignatureValid(info))
        return false;
    SelfState::confirm();  // the bootloader must come back here whatever happens
    job = info;
    done = 0;
    total = info.size;
    setMsg("Downloading...");
    st = State::Running;
    if (xTaskCreatePinnedToCore(task, "selfupdate", 16384, nullptr, 1, nullptr, 0) != pdPASS) {
        setMsg("Not enough memory");
        st = State::Error;
    }
    return true;
}
State state() { return st; }
uint32_t bytesDone() { return done; }
uint32_t bytesTotal() { return total; }
String message() {
    xSemaphoreTake(msgLock, portMAX_DELAY);
    const String m = msg;
    xSemaphoreGive(msgLock);
    return m;
}
void restart() {
    if (st != State::Ready) return;
    UpdateCheck::noteTrial(job.version.c_str());
    SelfState::clearOtadata();
    if (!SelfState::startTrial(3 - SelfState::place())) {
        UpdateCheck::noteTrial("");
        setMsg("Cannot switch to the new version");
        st = State::Error;
        return;
    }
    Serial.println("[update] restarting into the new version");
    Serial.flush();
    delay(100);
    esp_restart();
}
void reset() {
    if (st == State::Error) st = State::Idle;
}

void repair(void (*announce)()) {
    if (!SelfState::layoutOk() || SelfState::place() != 2) return;
    const esp_partition_t* p = SelfState::partition(1);
    uint8_t first = 0;
    if (esp_partition_read(p, 0, &first, 1) != ESP_OK || first == ESP_IMAGE_HEADER_MAGIC) return;
    if (announce) announce();
    Serial.printf("[update] place 1 repaired: %s\n", copyRunning(p) ? "ok" : "FAILED");
}
}  // namespace SelfUpdater
