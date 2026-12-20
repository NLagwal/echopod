#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "gfx/canvas.h"
#include "ui/theme.h"

typedef enum StatusPlayback {
    STATUS_PLAYBACK_NONE,
    STATUS_PLAYBACK_PLAYING,
    STATUS_PLAYBACK_PAUSED
} StatusPlayback;

typedef enum StatusRepeat {
    STATUS_REPEAT_OFF,
    STATUS_REPEAT_ONE,
    STATUS_REPEAT_ALL
} StatusRepeat;

typedef enum StatusPowerMode {
    STATUS_POWER_NORMAL,
    STATUS_POWER_SAVER,
    STATUS_POWER_PERFORMANCE
} StatusPowerMode;

enum {
    STATUS_BAR_LOW_BATTERY_PERCENT = 15,
    STATUS_BAR_PERCENT_CAPACITY = 8,
    STATUS_BAR_SLEEP_CAPACITY = 12
};

typedef struct StatusBarState {
    StatusPlayback playback;
    bool play_modes;
    bool shuffle;
    StatusRepeat repeat;
    bool battery_known;
    uint8_t battery_percent;
    bool charging;
    bool hide_percent;
    bool hide_bolt;
    StatusPowerMode power_mode;
    bool sleep_timer;
    uint32_t sleep_seconds;
} StatusBarState;

Rect status_bar_playback_area(const Theme *theme);
Rect status_bar_shuffle_area(const Theme *theme);
Rect status_bar_repeat_area(const Theme *theme);
Rect status_bar_repeat_icon_area(const Theme *theme, StatusBarState state);
Rect status_bar_battery_area(const Theme *theme);
int status_bar_battery_fill_width(uint8_t percent, int inner_width);
void status_bar_percent_text(uint8_t percent, char *text, size_t capacity);
void status_bar_sleep_text(uint32_t seconds, char *text, size_t capacity);
Rect status_bar_sleep_area(const Theme *theme, const char *text);
Rect status_bar_bolt_area(const Theme *theme);
Rect status_bar_percent_area(const Theme *theme, const char *text, bool charging);
Rect status_bar_power_area(const Theme *theme, StatusBarState state);
StatusBarState status_bar_fit(const Theme *theme, StatusBarState state);
void status_bar_draw(Canvas *canvas, const Theme *theme, StatusBarState state);
