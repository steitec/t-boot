#include <TBootKeyboard.h>
#include <unity.h>

void setUp() {}
void tearDown() {}

void level_sanitize() {
    for (int l = 0; l <= 3; ++l) TEST_ASSERT_EQUAL_UINT8(l, tbootSanitizeKbLevel(l));
    TEST_ASSERT_EQUAL_UINT8(2, tbootSanitizeKbLevel(4));
    TEST_ASSERT_EQUAL_UINT8(2, tbootSanitizeKbLevel(255));
    TEST_ASSERT_EQUAL_UINT8(2, tbootSanitizeKbLevel(-1));
}

void sleep_sanitize() {
    TEST_ASSERT_EQUAL_UINT8(0, tbootSanitizeSleepMinutes(0));
    TEST_ASSERT_EQUAL_UINT8(1, tbootSanitizeSleepMinutes(1));
    TEST_ASSERT_EQUAL_UINT8(5, tbootSanitizeSleepMinutes(5));
    TEST_ASSERT_EQUAL_UINT8(10, tbootSanitizeSleepMinutes(10));
    TEST_ASSERT_EQUAL_UINT8(5, tbootSanitizeSleepMinutes(2));
    TEST_ASSERT_EQUAL_UINT8(5, tbootSanitizeSleepMinutes(7));
    TEST_ASSERT_EQUAL_UINT8(5, tbootSanitizeSleepMinutes(255));
}

void duty_per_level() {
    TEST_ASSERT_EQUAL_UINT8(0, tbootKbLightDuty(0));
    TEST_ASSERT_EQUAL_UINT8(50, tbootKbLightDuty(1));
    TEST_ASSERT_EQUAL_UINT8(127, tbootKbLightDuty(2));
    TEST_ASSERT_EQUAL_UINT8(255, tbootKbLightDuty(3));
    TEST_ASSERT_EQUAL_UINT8(127, tbootKbLightDuty(9));
}

void sleep_due() {
    TEST_ASSERT_TRUE(tbootSleepDue(60000, 0, 1));
    TEST_ASSERT_FALSE(tbootSleepDue(59999, 0, 1));
    TEST_ASSERT_FALSE(tbootSleepDue(1000000, 0, 0));
    TEST_ASSERT_FALSE(tbootSleepDue(5000, 0xFFFFF000u, 1));                 // millis() wrapped
    TEST_ASSERT_TRUE(tbootSleepDue(0xFFFFF000u + 60000u, 0xFFFFF000u, 1));
    TEST_ASSERT_FALSE(tbootSleepDue(1000, 1500, 1));                       // activity "in the future"
}

void tkeyboard_reply() {
    TEST_ASSERT_TRUE(tbootIsTKeyboardReply(0xC3, 1));
    TEST_ASSERT_FALSE(tbootIsTKeyboardReply(0xC3, 0));
    TEST_ASSERT_FALSE(tbootIsTKeyboardReply(0x00, 0x00));
    TEST_ASSERT_FALSE(tbootIsTKeyboardReply('a', 0xC3));
}

void next_sleep() {
    TEST_ASSERT_EQUAL_UINT8(1, tbootNextSleepMinutes(0, 1));
    TEST_ASSERT_EQUAL_UINT8(5, tbootNextSleepMinutes(1, 1));
    TEST_ASSERT_EQUAL_UINT8(10, tbootNextSleepMinutes(5, 1));
    TEST_ASSERT_EQUAL_UINT8(0, tbootNextSleepMinutes(10, 1));
    TEST_ASSERT_EQUAL_UINT8(10, tbootNextSleepMinutes(0, -1));
    TEST_ASSERT_EQUAL_UINT8(1, tbootNextSleepMinutes(5, -1));
    TEST_ASSERT_EQUAL_UINT8(10, tbootNextSleepMinutes(7, 1));
}

void trackball_settles_after_quiet_time() {
    TEST_ASSERT_FALSE(tbootTrackballSettled(1100, 1000));  // pulses 100 ms ago: still rolling
    TEST_ASSERT_FALSE(tbootTrackballSettled(1249, 1000));
    TEST_ASSERT_TRUE(tbootTrackballSettled(1250, 1000));    // quiet for 250 ms
    TEST_ASSERT_TRUE(tbootTrackballSettled(100, 0xFFFFFF00u));  // millis() wrapped
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(level_sanitize);
    RUN_TEST(sleep_sanitize);
    RUN_TEST(duty_per_level);
    RUN_TEST(sleep_due);
    RUN_TEST(tkeyboard_reply);
    RUN_TEST(next_sleep);
    RUN_TEST(trackball_settles_after_quiet_time);
    return UNITY_END();
}
