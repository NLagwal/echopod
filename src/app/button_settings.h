#pragma once
#include "settings/settings.h"
#include "ui/choice_screen.h"
#include "ui/menu_screen.h"
#include <stdint.h>
typedef struct ButtonSettingsConfig {
    Settings *settings;
    const Theme *theme;
    void (*changed)(void *context, Settings *settings);
    void *context;
} ButtonSettingsConfig;
enum {
    BUTTON_ROW_FIRST = 0,
    BUTTON_ROW_RESET = BUTTON_ROW_FIRST + PLAYBACK_BUTTON_COUNT,
    BUTTON_ROW_COUNT = BUTTON_ROW_RESET + 1,
    BUTTON_LABEL_BYTES = 32
};
typedef struct ButtonSettings ButtonSettings;
typedef struct ButtonEntry {
    ButtonSettings *owner;
    PlaybackButton button;
} ButtonEntry;
struct ButtonSettings {
    ButtonSettingsConfig config;
    MenuScreen menu;
    ChoiceScreen choice;
    MenuItem items[BUTTON_ROW_COUNT];
    ButtonEntry entries[PLAYBACK_BUTTON_COUNT];
    char labels[PLAYBACK_BUTTON_COUNT][BUTTON_LABEL_BYTES];
};
Screen *button_settings_init(ButtonSettings *buttons, ButtonSettingsConfig config);
