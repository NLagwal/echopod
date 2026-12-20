#include "core/key_lock.h"
#include "core/deadline.h"
static bool combo_key(Key key)
{
    return key == KEY_PLAY || key == KEY_POWER;
}
static bool held(const KeyLock *lock, Key key)
{
    return (lock->held & (uint8_t)(1u << (unsigned)key)) != 0;
}
static void set_held(KeyLock *lock, Key key, bool down)
{
    uint8_t bit = (uint8_t)(1u << (unsigned)key);
    lock->held = down ? (uint8_t)(lock->held | bit) : (uint8_t)(lock->held & (uint8_t)~bit);
}
KeyLockVerdict key_lock_transition(KeyLock *lock, Key key, bool pressed, uint32_t now_ms)
{
    bool was_held = held(lock, key);
    set_held(lock, key, pressed);
    if (combo_key(key)) {
        bool both = held(lock, KEY_PLAY) && held(lock, KEY_POWER);
        if (pressed && !was_held && !lock->combo) {
            if (both && now_ms - lock->combo_since_ms <= KEY_LOCK_COMBO_WINDOW_MS) {
                lock->combo = true;
                lock->combo_done = false;
                lock->combo_since_ms = now_ms;
                return KEY_LOCK_COMBO_STARTED;
            }
            if (!both) {
                lock->combo_since_ms = now_ms;
            }
        }
        if (lock->combo) {
            if (pressed && !was_held && both && !lock->combo_done) {
                lock->combo_since_ms = now_ms;
            }
            lock->combo = held(lock, KEY_PLAY) || held(lock, KEY_POWER);
            return KEY_LOCK_SWALLOW;
        }
    }
    if (!lock->locked || key == KEY_POWER) {
        return KEY_LOCK_PASS;
    }
    return pressed && !was_held ? KEY_LOCK_REFUSED : KEY_LOCK_SWALLOW;
}
bool key_lock_update(KeyLock *lock, uint32_t now_ms)
{
    if (!lock->combo || lock->combo_done || !held(lock, KEY_PLAY) || !held(lock, KEY_POWER) ||
        !deadline_reached(now_ms, lock->combo_since_ms + KEY_LOCK_HOLD_MS)) {
        return false;
    }
    lock->combo_done = true;
    lock->locked = !lock->locked;
    return true;
}
void key_lock_interrupt(KeyLock *lock)
{
    lock->combo = false;
    lock->held =
        (uint8_t)(lock->held & (uint8_t)~(uint8_t)((1u << KEY_POWER) | (1u << KEY_VOLUME_UP) |
                                                   (1u << KEY_VOLUME_DOWN)));
}
