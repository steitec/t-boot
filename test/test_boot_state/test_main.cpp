#include <boot_state.h>
#include <string.h>
#include <unity.h>

static uint8_t sec[BS_SECTOR];
static uint32_t pos;

void setUp() { memset(sec, 0xFF, sizeof(sec)); pos = 0; }
void tearDown() {}

static void add(uint8_t type, uint8_t place) { bs_encode(type, place, sec + pos); pos += BS_RECORD; }
static bs_state_t scan() { bs_state_t s; bs_scan(sec, &s); return s; }
static void expectChoice(uint8_t place, uint8_t append) {
    bs_state_t s = scan();
    bs_choice_t c = bs_choose(&s);
    TEST_ASSERT_EQUAL_UINT8(place, c.place);
    TEST_ASSERT_EQUAL_UINT8(append, c.append);
}

void blank_starts_place_1() {
    bs_state_t s = scan();
    TEST_ASSERT_EQUAL_UINT8(1, s.active);
    TEST_ASSERT_EQUAL_UINT32(0, s.valid);
    TEST_ASSERT_EQUAL_UINT32(0, s.free_offset);
    TEST_ASSERT_FALSE(s.nvs_done);
    expectChoice(1, 0);
}
void remains_of_other_firmware() {
    for (uint32_t i = 0; i < BS_SECTOR; ++i) sec[i] = static_cast<uint8_t>(i * 37 + 11);
    bs_state_t s = scan();
    TEST_ASSERT_EQUAL_UINT32(0, s.valid);
    TEST_ASSERT_EQUAL_UINT32(BS_SECTOR, s.free_offset);
    expectChoice(1, 0);
}
void zeros_are_no_records() {
    memset(sec, 0, sizeof(sec));
    TEST_ASSERT_EQUAL_UINT32(0, scan().valid);
    expectChoice(1, 0);
}
void trial_then_confirm() {
    add(BS_TRIAL, 2);
    expectChoice(2, BS_ATTEMPT);
    add(BS_ATTEMPT, 2);
    TEST_ASSERT_EQUAL_UINT8(1, scan().active);
    add(BS_CONFIRM, 2);
    TEST_ASSERT_EQUAL_UINT8(0, scan().trial);
    expectChoice(2, 0);
}
void three_attempts_then_reject() {
    add(BS_TRIAL, 2);
    for (int i = 0; i < BS_MAX_ATTEMPTS; ++i) { expectChoice(2, BS_ATTEMPT); add(BS_ATTEMPT, 2); }
    expectChoice(1, BS_REJECT);
    add(BS_REJECT, 2);
    bs_state_t s = scan();
    TEST_ASSERT_EQUAL_UINT8(2, s.rejected);
    TEST_ASSERT_EQUAL_UINT8(0, s.trial);
    expectChoice(1, 0);
}
void reject_of_place_1_keeps_place_2() {
    add(BS_CONFIRM, 2);
    add(BS_TRIAL, 1);
    add(BS_REJECT, 1);
    expectChoice(2, 0);
}
void new_trial_resets_attempts_and_rejection() {
    add(BS_TRIAL, 2); add(BS_ATTEMPT, 2); add(BS_ATTEMPT, 2); add(BS_ATTEMPT, 2); add(BS_REJECT, 2);
    add(BS_TRIAL, 2);
    TEST_ASSERT_EQUAL_UINT8(0, scan().rejected);
    expectChoice(2, BS_ATTEMPT);
}
void half_record_is_skipped() {
    add(BS_CONFIRM, 2);
    uint8_t r[BS_RECORD];
    bs_encode(BS_TRIAL, 1, r);
    memcpy(sec + pos, r, 10);
    bs_state_t s = scan();
    TEST_ASSERT_EQUAL_UINT32(1, s.valid);
    TEST_ASSERT_EQUAL_UINT32(2 * BS_RECORD, s.free_offset);
    expectChoice(2, 0);
}
void every_flipped_bit_is_noticed() {
    add(BS_CONFIRM, 2);
    for (uint32_t b = 0; b < BS_RECORD * 8; ++b) {
        sec[b / 8] ^= 1u << (b % 8);
        TEST_ASSERT_EQUAL_UINT32(0, scan().valid);
        sec[b / 8] ^= 1u << (b % 8);
    }
}
void full_sector_does_not_try() {
    while (pos < BS_SECTOR - BS_RECORD) add(BS_CONFIRM, 1);
    add(BS_TRIAL, 2);
    TEST_ASSERT_EQUAL_UINT32(BS_SECTOR, scan().free_offset);
    expectChoice(1, 0);  // attempts could not be counted
}
void bad_place_is_ignored() {
    add(BS_CONFIRM, 0);
    add(BS_CONFIRM, 3);
    expectChoice(1, 0);
}
void migrations() {
    add(BS_NVS_DONE, 0);
    TEST_ASSERT_TRUE(scan().nvs_done);
    TEST_ASSERT_FALSE(scan().storage_done);
    add(BS_STORAGE_DONE, 0);
    TEST_ASSERT_TRUE(scan().storage_done);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(blank_starts_place_1);
    RUN_TEST(remains_of_other_firmware);
    RUN_TEST(zeros_are_no_records);
    RUN_TEST(trial_then_confirm);
    RUN_TEST(three_attempts_then_reject);
    RUN_TEST(reject_of_place_1_keeps_place_2);
    RUN_TEST(new_trial_resets_attempts_and_rejection);
    RUN_TEST(half_record_is_skipped);
    RUN_TEST(every_flipped_bit_is_noticed);
    RUN_TEST(full_sector_does_not_try);
    RUN_TEST(bad_place_is_ignored);
    RUN_TEST(migrations);
    return UNITY_END();
}
