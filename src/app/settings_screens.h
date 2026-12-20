#pragma once

#include <stdint.h>

#include "core/i18n.h"
#include "core/power_policy.h"
#include "engine/hidden_store.h"
#include "engine/player.h"
#include "engine/settings_store.h"
#include "screens/equalizer_screen.h"
#include "screens/folders_screen.h"
#include "ui/choice_screen.h"
#include "ui/menu_screen.h"
#include "ui/theme.h"
#include "ui/toast.h"

typedef enum SettingsGroup {
    SETTINGS_SOUND,
    SETTINGS_DISPLAY,
    SETTINGS_LIBRARY,
    SETTINGS_BUTTONS,
    SETTINGS_SYSTEM,
    SETTINGS_GROUP_COUNT
} SettingsGroup;

enum {
    SETTINGS_CHOICE_COUNT = 44,
    SAFE_VOLUME_OPTION_COUNT = 8,
    BUTTON_ROW_COUNT = PLAYBACK_BUTTON_COUNT + 1,
    BUTTON_LABEL_BYTES = 24,
    ABOUT_ITEM_COUNT = 5,
    SETTINGS_TOP_COUNT = 4 + SETTINGS_GROUP_COUNT,
    SETTINGS_GROUP_ROWS_MAX = 13,
    SETTINGS_LIST_ROWS_MAX = SETTINGS_MUSIC_MENU_ROWS
};

typedef struct SettingsContext {
    SettingsStore *store;
    Player *player;
    PowerPolicy *power;
    Toast *toast;
    bool *rescan_requested;
    EqualizerScreen *equalizer;
    FoldersScreen *folders;
    int sleep_option;
    Settings draft;
    bool draft_active;
} SettingsContext;

typedef struct SettingChoice {
    StringId title;
    const StringId *options;
    const char *const *plain_options;
    uint8_t option_count;
    uint8_t slot;
    int (*current)(const void *context);
    void (*choose)(void *context, int index);
    const char *(*describe)(int current);
} SettingChoice;

typedef struct SettingsScreens SettingsScreens;

struct SettingsScreens {
    SettingsContext context;
    const Theme *theme;
    MenuScreen menu;
    MenuScreen group;
    uint8_t selected[SETTINGS_GROUP_COUNT];
    uint8_t shown;
    int theme_original;
    uint8_t theme_original_option;
    uint8_t preview_slot;
    uint8_t preview_original;
    bool preview_active;
    MenuItem items[SETTINGS_TOP_COUNT];
    MenuItem rows[SETTINGS_GROUP_ROWS_MAX];
    union {
        ChoiceScreen choice;
        struct {
            MenuScreen list;
            MenuItem list_items[SETTINGS_LIST_ROWS_MAX];
        };
        struct {
            ChoiceScreen picker;
            const char *options[SAFE_VOLUME_OPTION_COUNT];
        } safe;
        struct {
            ChoiceScreen picker;
            HiddenStore store;
            const char *options[HIDDEN_CAPACITY];
        } hidden;
        struct {
            ChoiceScreen picker;
            const char *options[BUTTON_ROW_COUNT];
            char labels[PLAYBACK_BUTTON_COUNT][BUTTON_LABEL_BYTES];
            uint8_t selected;
            bool action;
        } buttons;
    };
};

Screen *settings_screens_init(SettingsScreens *screens, SettingsContext context,
                              const Theme *theme);
