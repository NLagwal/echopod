#pragma once

#include <stdint.h>

#include "button_settings.h"
#include "core/i18n.h"
#include "core/power_policy.h"
#include "engine/hidden_store.h"
#include "engine/player.h"
#include "engine/settings_store.h"
#include "screens/bluetooth_screen.h"
#include "screens/date_time_screen.h"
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
    SETTINGS_CHOICE_COUNT = 37,
    SAFE_VOLUME_OPTION_COUNT = 8,
    ABOUT_ITEM_COUNT = 5,
    SETTINGS_TOP_COUNT = 5 + SETTINGS_GROUP_COUNT,
    SETTINGS_GROUP_ROWS_MAX = 12,
    SETTINGS_LIST_ROWS_MAX = SETTINGS_MUSIC_MENU_ROWS
};

typedef struct SettingsContext {
    SettingsStore *store;
    Player *player;
    PowerPolicy *power;
    Toast *toast;
    bool *rescan_requested;
    BluetoothScreen *bluetooth;
    EqualizerScreen *equalizer;
    DateTimeScreen *date_time;
    FoldersScreen *folders;
    int sleep_option;
} SettingsContext;

typedef struct SettingChoice {
    StringId title;
    const StringId *options;
    const char *const *plain_options;
    int option_count;
    int (*current)(const void *context);
    void (*choose)(void *context, int index);
    const char *(*describe)(int current);
    uint8_t slot;
} SettingChoice;

typedef struct SettingsScreens SettingsScreens;

typedef struct SettingsEntry {
    const SettingChoice *choice;
    SettingsScreens *owner;
} SettingsEntry;

typedef struct SettingsGroupLink {
    SettingsScreens *owner;
    uint8_t group;
} SettingsGroupLink;

struct SettingsScreens {
    SettingsContext context;
    const Theme *theme;
    MenuScreen menu;
    MenuScreen group;
    SettingsEntry entries[SETTINGS_CHOICE_COUNT];
    SettingsGroupLink links[SETTINGS_GROUP_COUNT];
    uint8_t selected[SETTINGS_GROUP_COUNT];
    uint8_t shown;
    MenuItem items[SETTINGS_TOP_COUNT];
    MenuItem rows[SETTINGS_GROUP_ROWS_MAX];
    const char *safe_volume_options[SAFE_VOLUME_OPTION_COUNT];
    union {
        ChoiceScreen choice;
        struct {
            MenuScreen list;
            MenuItem list_items[SETTINGS_LIST_ROWS_MAX];
        };
    };
    ButtonSettings buttons;
    MenuScreen backup_menu;
    MenuItem backup_items[2];
    HiddenStore hidden;
    const char *hidden_options[HIDDEN_CAPACITY];
};

Screen *settings_screens_init(SettingsScreens *screens, SettingsContext context,
                              const Theme *theme);
