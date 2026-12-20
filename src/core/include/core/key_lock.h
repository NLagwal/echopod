#pragma once
#include "core/key.h"
#include <stdbool.h>
#include <stdint.h>
enum {
    KEY_LOCK_HOLD_MS = 1000,
    KEY_LOCK_COMBO_WINDOW_MS = 250
};
typedef enum KeyLockVerdict {
    KEY_LOCK_PASS,
    KEY_LOCK_SWALLOW,
    KEY_LOCK_COMBO_STARTED,
    KEY_LOCK_REFUSED
} KeyLockVerdict;
typedef struct KeyLock {
    uint32_t combo_since_ms;
    uint32_t combo_press_ms[2];
    uint8_t held;
    bool locked;
    bool combo;
    bool combo_done;
} KeyLock;
KeyLockVerdict key_lock_transition(KeyLock *lock, Key key, bool pressed, uint32_t now_ms);
bool key_lock_update(KeyLock *lock, uint32_t now_ms);
void key_lock_interrupt(KeyLock *lock);
