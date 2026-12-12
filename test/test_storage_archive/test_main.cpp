#include <StorageArchive.h>
#include <string.h>
#include <unity.h>

using namespace storagearchive;

void setUp() {}
void tearDown() {}

static void sum(const uint8_t* d, size_t n, uint8_t out[32]) {  // stands in for SHA-256
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ d[i]) * 16777619u;
    for (int i = 0; i < 32; ++i) out[i] = static_cast<uint8_t>(h >> (8 * (i % 4)));
}
static std::vector<Entry> sample() {
    return {{"/system", true, {}}, {"/system/state", false, {1, 2, 3}}, {"/slot0", true, {}},
            {"/slot0/empty", false, {}}, {"/slot0/big", false, std::vector<uint8_t>(10000, 0xAB)}};
}

void round_trip() {
    auto a = pack(sample(), sum);
    TEST_ASSERT_EQUAL_UINT32(a.size(), archiveSize(a.data(), a.size()));
    std::vector<Entry> out;
    TEST_ASSERT_TRUE(unpack(a.data(), a.size(), sum, out));
    auto in = sample();
    TEST_ASSERT_EQUAL_UINT32(in.size(), out.size());
    for (size_t i = 0; i < in.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING(in[i].path.c_str(), out[i].path.c_str());
        TEST_ASSERT_EQUAL(in[i].dir, out[i].dir);
        TEST_ASSERT_TRUE(in[i].data == out[i].data);
    }
}
void no_files() {
    auto a = pack({}, sum);
    std::vector<Entry> out;
    TEST_ASSERT_TRUE(unpack(a.data(), a.size(), sum, out));
    TEST_ASSERT_EQUAL_UINT32(0, out.size());
}
void trailing_flash_is_fine() {
    auto a = pack(sample(), sum);
    a.resize(a.size() + 500, 0xFF);
    std::vector<Entry> out;
    TEST_ASSERT_TRUE(unpack(a.data(), a.size(), sum, out));
}
void truncated_or_changed() {
    const auto a = pack(sample(), sum);
    std::vector<Entry> out;
    for (size_t n : {size_t(0), size_t(7), kHeader - 1, kHeader, a.size() - 1}) TEST_ASSERT_FALSE(unpack(a.data(), n, sum, out));
    for (size_t i : {size_t(0), size_t(9), size_t(20), kHeader, kHeader + 3, a.size() - 1}) {
        auto b = a;
        b[i] ^= 1;
        TEST_ASSERT_FALSE(unpack(b.data(), b.size(), sum, out));
        TEST_ASSERT_EQUAL_UINT32(0, out.size());
    }
    std::vector<uint8_t> blank(4096, 0xFF);
    TEST_ASSERT_EQUAL_UINT32(0, archiveSize(blank.data(), blank.size()));
}
void free_run() {
    std::vector<bool> u(10, false);
    u[2] = u[6] = true;
    TEST_ASSERT_EQUAL(0, findFreeRun(u, 0, 10, 2));
    TEST_ASSERT_EQUAL(3, findFreeRun(u, 0, 10, 3));
    TEST_ASSERT_EQUAL(7, findFreeRun(u, 4, 10, 3));
    TEST_ASSERT_EQUAL(-1, findFreeRun(u, 0, 10, 4));
    TEST_ASSERT_EQUAL(-1, findFreeRun(u, 8, 10, 3));
    TEST_ASSERT_EQUAL(-1, findFreeRun(u, 0, 20, 4));
}
void blocks_and_order() {
    TEST_ASSERT_EQUAL_UINT32(2 + 2 + 1 + 2 + 1 + 4, blocksNeeded(sample(), 4096));
    TEST_ASSERT_TRUE(restoreRank("/system/state") < restoreRank("/slot0/x"));
    TEST_ASSERT_TRUE(restoreRank("/slot1") < restoreRank("/shared/a"));
    TEST_ASSERT_TRUE(restoreRank("/shared") < restoreRank("/other"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(round_trip);
    RUN_TEST(no_files);
    RUN_TEST(trailing_flash_is_fine);
    RUN_TEST(truncated_or_changed);
    RUN_TEST(free_run);
    RUN_TEST(blocks_and_order);
    return UNITY_END();
}
