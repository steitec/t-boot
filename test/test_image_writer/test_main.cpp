#include <ImageWriter.h>
#include <unity.h>
#include <vector>

namespace {
constexpr uint32_t kPart = 3 * 65536;

struct FakeFlash {
    std::vector<uint8_t> mem = std::vector<uint8_t>(kPart, 0xE9);  // an old firmware
    bool valid = true;
    int failWriteAt = -1;
    uint32_t size() const { return mem.size(); }
    bool erase(uint32_t off, uint32_t len) {
        if (off + len > mem.size()) return false;
        std::fill_n(mem.begin() + off, len, 0xFF);
        return true;
    }
    bool write(uint32_t off, const uint8_t* d, uint32_t len) {
        if (static_cast<int>(off) == failWriteAt || off + len > mem.size()) return false;
        for (uint32_t i = 0; i < len; ++i) mem[off + i] &= d[i];  // like NOR flash
        return true;
    }
    bool verify() { return valid; }
};

std::vector<uint8_t> image(uint32_t len) {
    std::vector<uint8_t> v(len);
    for (uint32_t i = 0; i < len; ++i) v[i] = i * 7 + i / 4096;
    v[0] = 0xE9;
    return v;
}

template <class W>
bool writeAll(W& w, const std::vector<uint8_t>& img, uint32_t upTo) {
    for (uint32_t off = 0; off < upTo; off += 4096)
        if (!w.write(img.data() + off, std::min<uint32_t>(4096, upTo - off))) return false;
    return true;
}

bool headEmpty(const FakeFlash& f) {
    for (uint32_t i = 0; i < 4096; ++i)
        if (f.mem[i] != 0xFF) return false;
    return true;
}
}  // namespace

void setUp() {}
void tearDown() {}

void test_complete_image() {
    FakeFlash f;
    const auto img = image(70000);
    ImageWriter<FakeFlash&> w(f);
    TEST_ASSERT_TRUE(writeAll(w, img, img.size()));
    TEST_ASSERT_TRUE(w.finish());
    TEST_ASSERT_EQUAL_MEMORY(img.data(), f.mem.data(), img.size());
}

void test_interrupted_leaves_slot_empty() {
    const auto img = image(150000);
    for (uint32_t upTo : {0u, 4096u, 8192u, 65536u, 131072u}) {
        FakeFlash f;
        ImageWriter<FakeFlash&> w(f);
        TEST_ASSERT_TRUE(writeAll(w, img, upTo));
        TEST_ASSERT_TRUE(headEmpty(f));  // no finish(): connection lost, wrong sha256, power loss
    }
}

void test_invalid_image_is_erased() {
    FakeFlash f;
    f.valid = false;
    ImageWriter<FakeFlash&> w(f);
    TEST_ASSERT_TRUE(writeAll(w, image(9000), 9000));
    TEST_ASSERT_FALSE(w.finish());
    TEST_ASSERT_TRUE(headEmpty(f));
}

void test_write_error() {
    FakeFlash f;
    f.failWriteAt = 8192;
    ImageWriter<FakeFlash&> w(f);
    TEST_ASSERT_FALSE(writeAll(w, image(20000), 20000));
    TEST_ASSERT_FALSE(w.finish());
    TEST_ASSERT_TRUE(headEmpty(f));
}

void test_too_large() {
    FakeFlash f;
    ImageWriter<FakeFlash&> w(f);
    TEST_ASSERT_FALSE(writeAll(w, image(kPart + 4), kPart + 4));
    TEST_ASSERT_FALSE(w.finish());
    TEST_ASSERT_TRUE(headEmpty(f));
}

void test_nothing_written() {
    FakeFlash f;
    ImageWriter<FakeFlash&> w(f);
    TEST_ASSERT_FALSE(w.finish());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_complete_image);
    RUN_TEST(test_interrupted_leaves_slot_empty);
    RUN_TEST(test_invalid_image_is_erased);
    RUN_TEST(test_write_error);
    RUN_TEST(test_too_large);
    RUN_TEST(test_nothing_written);
    return UNITY_END();
}
