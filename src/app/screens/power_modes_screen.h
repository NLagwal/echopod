#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "engine/settings_store.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include "ui/toast.h"

typedef struct PowerModesConfig {
    SettingsStore *store;
    const Theme *theme;
    const PowerMode *effective_mode;
    Toast *toast;
} PowerModesConfig;

typedef struct PowerModesScreen {
    Screen screen;
    PowerModesConfig config;
    int selected;
    uint32_t now_ms;
} PowerModesScreen;

void power_mode_estimate(PowerMode mode, uint8_t *audio_hours, uint8_t *idle_hours);
void power_mode_remaining(PowerMode mode, uint8_t percent, bool known, uint16_t *audio_tenths,
                          uint16_t *idle_tenths);
const char *power_mode_name(PowerMode mode);
Screen *power_modes_screen_init(PowerModesScreen *screen, PowerModesConfig config);
