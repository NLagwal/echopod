#include "check.h"
#include "core/key_lock.h"
static void unlocked_keys_pass(void)
{
    KeyLock lock = {0};
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_PLAY, true, 0));
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_PLAY, false, 10));
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_POWER, true, 20));
}
static void holding_play_and_power_locks_and_unlocks(void)
{
    KeyLock lock = {0};
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_PLAY, true, 100));
    CHECK_EQUAL(KEY_LOCK_COMBO_STARTED, key_lock_transition(&lock, KEY_POWER, true, 150));
    CHECK(!key_lock_update(&lock, 1000));
    CHECK(key_lock_update(&lock, 1150));
    CHECK(lock.locked);
    CHECK(!key_lock_update(&lock, 1200));
    CHECK_EQUAL(KEY_LOCK_SWALLOW, key_lock_transition(&lock, KEY_POWER, false, 1300));
    CHECK_EQUAL(KEY_LOCK_SWALLOW, key_lock_transition(&lock, KEY_PLAY, false, 1310));
    CHECK_EQUAL(KEY_LOCK_REFUSED, key_lock_transition(&lock, KEY_MENU, true, 1400));
    CHECK_EQUAL(KEY_LOCK_SWALLOW, key_lock_transition(&lock, KEY_MENU, false, 1450));
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_POWER, true, 1500));
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_POWER, false, 1550));
    CHECK_EQUAL(KEY_LOCK_REFUSED, key_lock_transition(&lock, KEY_PLAY, true, 2000));
    CHECK_EQUAL(KEY_LOCK_COMBO_STARTED, key_lock_transition(&lock, KEY_POWER, true, 2050));
    CHECK(key_lock_update(&lock, 3050));
    CHECK(!lock.locked);
    CHECK_EQUAL(KEY_LOCK_SWALLOW, key_lock_transition(&lock, KEY_POWER, false, 3100));
    CHECK_EQUAL(KEY_LOCK_SWALLOW, key_lock_transition(&lock, KEY_PLAY, false, 3110));
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_MENU, true, 3200));
}
static void a_short_combo_does_not_toggle(void)
{
    KeyLock lock = {0};
    key_lock_transition(&lock, KEY_POWER, true, 100);
    CHECK_EQUAL(KEY_LOCK_COMBO_STARTED, key_lock_transition(&lock, KEY_PLAY, true, 200));
    CHECK(!key_lock_update(&lock, 1100));
    key_lock_transition(&lock, KEY_POWER, false, 1150);
    key_lock_transition(&lock, KEY_PLAY, false, 1160);
    CHECK(!lock.locked);
    CHECK(!key_lock_update(&lock, 1400));
}
static void a_late_second_key_does_not_start_the_combo(void)
{
    KeyLock lock = {0};
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_PLAY, true, 100));
    CHECK_EQUAL(KEY_LOCK_PASS, key_lock_transition(&lock, KEY_POWER, true, 500));
    CHECK(!key_lock_update(&lock, 1500));
    CHECK(!lock.locked);
    CHECK(!lock.combo);
}
static void a_locked_combo_unlocks_even_with_a_slow_second_key(void)
{
    KeyLock lock = {.locked = true};
    CHECK_EQUAL(KEY_LOCK_REFUSED, key_lock_transition(&lock, KEY_PLAY, true, 100));
    CHECK_EQUAL(KEY_LOCK_COMBO_STARTED, key_lock_transition(&lock, KEY_POWER, true, 1000));
    CHECK(key_lock_update(&lock, 2000));
    CHECK(!lock.locked);
}
static void releasing_and_repressing_starts_a_new_combo(void)
{
    KeyLock lock = {0};
    key_lock_transition(&lock, KEY_PLAY, true, 100);
    key_lock_transition(&lock, KEY_POWER, true, 500);
    key_lock_transition(&lock, KEY_PLAY, false, 600);
    key_lock_transition(&lock, KEY_POWER, false, 610);
    key_lock_transition(&lock, KEY_PLAY, true, 700);
    CHECK_EQUAL(KEY_LOCK_COMBO_STARTED, key_lock_transition(&lock, KEY_POWER, true, 800));
}
static void interrupt_clears_the_combo(void)
{
    KeyLock lock = {0};
    key_lock_transition(&lock, KEY_PLAY, true, 100);
    key_lock_transition(&lock, KEY_POWER, true, 150);
    key_lock_interrupt(&lock);
    CHECK(!lock.combo);
    CHECK(!key_lock_update(&lock, 2000));
}
int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(unlocked_keys_pass),
        TEST_CASE(holding_play_and_power_locks_and_unlocks),
        TEST_CASE(a_short_combo_does_not_toggle),
        TEST_CASE(a_late_second_key_does_not_start_the_combo),
        TEST_CASE(a_locked_combo_unlocks_even_with_a_slow_second_key),
        TEST_CASE(releasing_and_repressing_starts_a_new_combo),
        TEST_CASE(interrupt_clears_the_combo),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
