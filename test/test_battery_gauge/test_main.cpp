#include <BatteryGauge.h>
#include <unity.h>

using namespace battery;

void setUp() {}
void tearDown() {}

void curve_clamps_at_ends() {
    TEST_ASSERT_EQUAL(0, percentFromMv(3000));
    TEST_ASSERT_EQUAL(0, percentFromMv(3300));
    TEST_ASSERT_EQUAL(100, percentFromMv(4150));
    TEST_ASSERT_EQUAL(100, percentFromMv(4300));
}

void curve_hits_and_interpolates_points() {
    TEST_ASSERT_EQUAL(50, percentFromMv(3790));
    TEST_ASSERT_EQUAL(52, percentFromMv(3795));  // halfway between 50 % and 55 %
}

void curve_is_monotonic() {
    int last = 0;
    for (int mv = 3200; mv <= 4300; mv += 5) {
        const int p = percentFromMv(mv);
        TEST_ASSERT_TRUE(p >= last);
        last = p;
    }
}

void curve_plateau_is_wide() {
    // The flat middle of a LiPo: 3.75-3.85 V must span a large range, not ~12 % like a linear map
    TEST_ASSERT_TRUE(percentFromMv(3850) - percentFromMv(3750) >= 20);
}

void gauge_unknown_before_first_sample() {
    Gauge g;
    TEST_ASSERT_FALSE(g.valid());
    TEST_ASSERT_EQUAL(-1, g.percent());
}

void gauge_first_sample_is_taken_directly() {
    Gauge g;
    g.addSample(3790, false);
    TEST_ASSERT_TRUE(g.valid());
    TEST_ASSERT_EQUAL(50, g.percent());
}

void gauge_ignores_single_load_dip() {
    Gauge g;
    g.addSample(3900, false);  // 70 %
    g.addSample(3700, false);  // one WiFi burst
    TEST_ASSERT_TRUE(g.percent() >= 65);
}

void gauge_follows_sustained_drop() {
    Gauge g;
    g.addSample(3900, false);
    for (int i = 0; i < 60; ++i) g.addSample(3700, false);
    TEST_ASSERT_EQUAL(25, g.percent());
}

void gauge_does_not_creep_up_on_small_rise() {
    Gauge g;
    g.addSample(3790, false);  // 50 %
    for (int i = 0; i < 60; ++i) g.addSample(3795, false);  // 52 %: below hysteresis
    TEST_ASSERT_EQUAL(50, g.percent());
}

void gauge_recovers_on_large_rise() {
    Gauge g;
    g.addSample(3700, false);  // 25 %, e.g. measured under heavy load
    for (int i = 0; i < 60; ++i) g.addSample(3790, false);
    TEST_ASSERT_INT_WITHIN(2, 50, g.percent());  // rises in steps of the hysteresis
}

void gauge_no_flicker_around_value() {
    Gauge g;
    g.addSample(3790, false);
    int lo = 100, hi = 0;
    for (int i = 0; i < 100; ++i) {
        g.addSample(i % 2 ? 3770 : 3810, false);  // +-20 mV noise
        lo = g.percent() < lo ? g.percent() : lo;
        hi = g.percent() > hi ? g.percent() : hi;
    }
    TEST_ASSERT_TRUE(hi - lo <= 3);
}

void gauge_charging_when_usb_plugged() {
    Gauge g;
    g.addSample(3800, true);
    TEST_ASSERT_TRUE(g.charging());
}

void gauge_charging_when_voltage_above_full() {
    Gauge g;
    g.addSample(4200, false);
    TEST_ASSERT_TRUE(g.charging());
}

void gauge_not_charging_on_battery() {
    Gauge g;
    g.addSample(3900, false);
    TEST_ASSERT_FALSE(g.charging());
}

void gauge_restarts_after_charging_ends() {
    Gauge g;
    g.addSample(3700, false);  // 25 %
    for (int i = 0; i < 30; ++i) g.addSample(4100, true);
    g.addSample(3970, false);  // unplugged: real level is 80 %
    TEST_ASSERT_FALSE(g.charging());
    TEST_ASSERT_EQUAL(80, g.percent());
}

void gauge_usb_unplug_ends_charging_at_once() {
    Gauge g;
    for (int i = 0; i < 30; ++i) g.addSample(4250, true);
    g.addSample(4190, false);  // freshly charged battery still above the charge threshold
    TEST_ASSERT_FALSE(g.charging());
    TEST_ASSERT_EQUAL(100, g.percent());
    for (int i = 0; i < 10; ++i) g.addSample(4190, false);
    TEST_ASSERT_FALSE(g.charging());
}

void gauge_charger_without_usb_detected_on_rise() {
    Gauge g;
    for (int i = 0; i < 30; ++i) g.addSample(4250, true);
    g.addSample(4190, false);
    for (int i = 0; i < 30; ++i) g.addSample(4100, false);  // discharged below the threshold
    for (int i = 0; i < 30; ++i) g.addSample(4220, false);  // power-only charger plugged in
    TEST_ASSERT_TRUE(g.charging());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(curve_clamps_at_ends);
    RUN_TEST(curve_hits_and_interpolates_points);
    RUN_TEST(curve_is_monotonic);
    RUN_TEST(curve_plateau_is_wide);
    RUN_TEST(gauge_unknown_before_first_sample);
    RUN_TEST(gauge_first_sample_is_taken_directly);
    RUN_TEST(gauge_ignores_single_load_dip);
    RUN_TEST(gauge_follows_sustained_drop);
    RUN_TEST(gauge_does_not_creep_up_on_small_rise);
    RUN_TEST(gauge_recovers_on_large_rise);
    RUN_TEST(gauge_no_flicker_around_value);
    RUN_TEST(gauge_charging_when_usb_plugged);
    RUN_TEST(gauge_charging_when_voltage_above_full);
    RUN_TEST(gauge_not_charging_on_battery);
    RUN_TEST(gauge_restarts_after_charging_ends);
    RUN_TEST(gauge_usb_unplug_ends_charging_at_once);
    RUN_TEST(gauge_charger_without_usb_detected_on_rise);
    return UNITY_END();
}
