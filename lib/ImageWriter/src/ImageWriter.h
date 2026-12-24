#pragma once
#include <stdint.h>
#include <string.h>
#include <memory>
#include <new>

// Writes an app image sequentially and holds back its first sector until finish(). Until then the
// partition is recognisably empty, also after an error or a power loss: nothing half-written can be
// shown as a firmware or started.
//
// Flash: size(), erase(offset, len), write(offset, data, len), verify() (is the whole image valid?).
template <class Flash>
class ImageWriter {
public:
    static constexpr uint32_t kSector = 4096;
    static constexpr uint32_t kEraseStep = 65536;

    // Erases the beginning at once: the old content is gone from here on.
    explicit ImageWriter(Flash flash) : flash_(flash), first_(new (std::nothrow) uint8_t[kSector]) {
        const bool erased = flash_.erase(0, kEraseStep);
        ok_ = first_ && erased;
        erased_ = kEraseStep;
    }
    // `len` is a whole sector except for the last call, there a multiple of 4.
    bool write(const uint8_t* d, uint32_t len) {
        if (!ok_ || len > kSector || pos_ + len > flash_.size()) return ok_ = false;
        while (pos_ + len > erased_) {
            if (!flash_.erase(erased_, kEraseStep)) return ok_ = false;
            erased_ += kEraseStep;
        }
        if (pos_ == 0) {
            memset(first_.get(), 0xFF, kSector);
            memcpy(first_.get(), d, len);
        } else if (!flash_.write(pos_, d, len)) {
            return ok_ = false;
        }
        pos_ += len;
        return true;
    }
    // Writes the first sector and checks the image; an invalid one is made unrecognisable again.
    bool finish() {
        if (!ok_ || pos_ == 0) return false;
        if (flash_.write(0, first_.get(), kSector) && flash_.verify()) return true;
        flash_.erase(0, kSector);
        return false;
    }

private:
    Flash flash_;
    std::unique_ptr<uint8_t[]> first_;
    uint32_t pos_ = 0, erased_ = 0;
    bool ok_ = false;
};
