#include <SpiffsVaultPlan.h>
#include <unity.h>

using namespace vault;

static State st(int owner, int last, uint8_t mask) {
    State s;
    s.known = true;
    s.owner = owner;
    s.lastLaunched = last;
    s.backupMask = mask;
    return s;
}

static void expectPlan(const LaunchPlan& p, bool refuse, bool backup, bool restore, bool erase) {
    TEST_ASSERT_EQUAL(refuse, p.refuse);
    TEST_ASSERT_EQUAL(backup, p.backupOwner);
    TEST_ASSERT_EQUAL(restore, p.restore);
    TEST_ASSERT_EQUAL(erase, p.erase);
}

void setUp() {}
void tearDown() {}

void unknown_state_is_noop() { expectPlan(planLaunch(State{}, 0, false), false, false, false, false); }

void same_slot_needs_nothing() { expectPlan(planLaunch(st(0, 0, 0), 0, false), false, false, false, false); }

void fresh_device_starts_without_sd() { expectPlan(planLaunch(st(-1, -1, 0), 0, false), false, false, false, true); }

void switch_from_dirty_owner_without_sd_refused() {
    expectPlan(planLaunch(st(0, 0, 0), 1, false), true, false, false, false);
}

void switch_from_dirty_owner_with_sd() {
    expectPlan(planLaunch(st(0, 0, 0b10), 1, true), false, true, true, false);
}

void switch_from_dirty_owner_with_sd_no_target_backup() {
    expectPlan(planLaunch(st(0, 0, 0), 1, true), false, true, false, true);
}

void switch_from_clean_owner_without_sd_no_backup() {
    expectPlan(planLaunch(st(0, -1, 0b01), 1, false), false, false, false, true);
}

void target_backup_without_sd_refused() {
    expectPlan(planLaunch(st(-1, -1, 0b10), 1, false), true, false, false, false);
}

void failed_backup_keeps_dirty() {
    State s = st(0, 0, 0);
    TEST_ASSERT_TRUE(needsBootBackup(s));  // no afterBackup -> still dirty
    s = afterBackup(s);
    TEST_ASSERT_FALSE(needsBootBackup(s));
    TEST_ASSERT_EQUAL_UINT8(0b01, s.backupMask);
    TEST_ASSERT_EQUAL(kNone, s.lastLaunched);
}

void unknown_state_never_needs_backup() { TEST_ASSERT_FALSE(needsBootBackup(State{})); }

void switch_and_same_slot_update_state() {
    State s = afterSwitch(st(0, -1, 0b01), 1);
    TEST_ASSERT_EQUAL(1, s.owner);
    TEST_ASSERT_EQUAL(1, s.lastLaunched);
    s = afterBackup(s);
    s = afterSameSlotLaunch(s, 1);
    TEST_ASSERT_TRUE(dirty(s));
}

void wipe_owner_resets() {
    State s = afterWipe(st(1, 1, 0b11), 1);
    TEST_ASSERT_EQUAL(kNone, s.owner);
    TEST_ASSERT_EQUAL(kNone, s.lastLaunched);
    TEST_ASSERT_EQUAL_UINT8(0b01, s.backupMask);
}

void wipe_other_slot_keeps_owner() {
    State s = afterWipe(st(0, 0, 0b11), 1);
    TEST_ASSERT_EQUAL(0, s.owner);
    TEST_ASSERT_EQUAL(0, s.lastLaunched);
    TEST_ASSERT_EQUAL_UINT8(0b01, s.backupMask);
}

void roundtrip_serialize() {
    State s = st(1, -1, 0b10);
    State r = parse(serialize(s));
    TEST_ASSERT_TRUE(r.known);
    TEST_ASSERT_EQUAL(s.owner, r.owner);
    TEST_ASSERT_EQUAL(s.lastLaunched, r.lastLaunched);
    TEST_ASSERT_EQUAL_UINT8(s.backupMask, r.backupMask);
    TEST_ASSERT_FALSE(parse("").known);
    TEST_ASSERT_FALSE(parse("x y z").known);
}

void adopt_existing_data_for_last_slot() {
    State s = adopt(0, kNone, 2, true, 0);
    TEST_ASSERT_TRUE(s.known);
    TEST_ASSERT_EQUAL(0, s.owner);
    TEST_ASSERT_TRUE(dirty(s));  // gets saved at the next start
}

void adopt_blank_partition_owns_nothing() {
    State s = adopt(0, kNone, 2, false, 0);
    TEST_ASSERT_TRUE(s.known);
    TEST_ASSERT_EQUAL(kNone, s.owner);
}

void adopt_falls_back_to_active_slot() {
    State s = adopt(kNone, 1, 2, true, 0);
    TEST_ASSERT_EQUAL(1, s.owner);
    TEST_ASSERT_TRUE(dirty(s));
}

void adopt_ignores_out_of_range_slot() { TEST_ASSERT_EQUAL(kOrphan, adopt(2, kNone, 2, true, 0).owner); }

void adopt_unknown_owner_keeps_data_as_orphan() {
    State s = adopt(kNone, kNone, 2, true, 0);
    TEST_ASSERT_EQUAL(kOrphan, s.owner);
    TEST_ASSERT_TRUE(needsBootBackup(s));
    expectPlan(planLaunch(s, 0, false), true, false, false, false);
    expectPlan(planLaunch(s, 0, true), false, true, false, true);
}

void orphan_after_backup_not_dirty() {
    State s = afterBackup(adopt(kNone, kNone, 2, true, 0b01));
    TEST_ASSERT_FALSE(dirty(s));
    TEST_ASSERT_EQUAL(kOrphan, s.owner);
    TEST_ASSERT_EQUAL_UINT8(0b01, s.backupMask);
}

void adopt_takes_mask_from_sd() {
    State s = adopt(0, kNone, 2, true, 0b10);
    TEST_ASSERT_EQUAL_UINT8(0b10, s.backupMask);
    expectPlan(planLaunch(s, 1, true), false, true, true, false);
}

void partition_unowned_before_destructive_step() {
    State s = beforeDestructive(st(0, -1, 0b01));
    TEST_ASSERT_EQUAL(kNone, s.owner);
    TEST_ASSERT_EQUAL(kNone, s.lastLaunched);
    TEST_ASSERT_EQUAL_UINT8(0b01, s.backupMask);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(unknown_state_is_noop);
    RUN_TEST(same_slot_needs_nothing);
    RUN_TEST(fresh_device_starts_without_sd);
    RUN_TEST(switch_from_dirty_owner_without_sd_refused);
    RUN_TEST(switch_from_dirty_owner_with_sd);
    RUN_TEST(switch_from_dirty_owner_with_sd_no_target_backup);
    RUN_TEST(switch_from_clean_owner_without_sd_no_backup);
    RUN_TEST(target_backup_without_sd_refused);
    RUN_TEST(failed_backup_keeps_dirty);
    RUN_TEST(unknown_state_never_needs_backup);
    RUN_TEST(switch_and_same_slot_update_state);
    RUN_TEST(wipe_owner_resets);
    RUN_TEST(wipe_other_slot_keeps_owner);
    RUN_TEST(roundtrip_serialize);
    RUN_TEST(adopt_existing_data_for_last_slot);
    RUN_TEST(adopt_blank_partition_owns_nothing);
    RUN_TEST(adopt_falls_back_to_active_slot);
    RUN_TEST(adopt_ignores_out_of_range_slot);
    RUN_TEST(adopt_unknown_owner_keeps_data_as_orphan);
    RUN_TEST(orphan_after_backup_not_dirty);
    RUN_TEST(adopt_takes_mask_from_sd);
    RUN_TEST(partition_unowned_before_destructive_step);
    return UNITY_END();
}
