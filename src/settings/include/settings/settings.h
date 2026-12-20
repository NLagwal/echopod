#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "playback/play_queue.h"

typedef enum GainLevel {
    GAIN_LOW,
    GAIN_HIGH
} GainLevel;

typedef enum OutputJack {
    OUTPUT_AUTO,
    OUTPUT_SINGLE_ENDED,
    OUTPUT_BALANCED
} OutputJack;

typedef enum StartScreen {
    START_MAIN_MENU,
    START_NOW_PLAYING,
    START_ALBUMS,
    START_ARTISTS,
    START_FAVORITES,
    START_PLAYLISTS,
    START_COVER_FLOW,
    START_ALBUM_ARTISTS,
    START_GENRES,
    START_FOLDERS,
    START_ALL_SONGS
} StartScreen;

typedef enum UsbMode {
    USB_MODE_STORAGE,
    USB_MODE_DAC,
    USB_MODE_MTP
} UsbMode;

typedef enum Language {
    LANGUAGE_ENGLISH,
    LANGUAGE_CHINESE,
    LANGUAGE_JAPANESE,
    LANGUAGE_KOREAN,
    LANGUAGE_GERMAN,
    LANGUAGE_FRENCH,
    LANGUAGE_SPANISH,
    LANGUAGE_ITALIAN,
    LANGUAGE_PORTUGUESE,
    LANGUAGE_DUTCH,
    LANGUAGE_SWEDISH,
    LANGUAGE_DANISH,
    LANGUAGE_NORWEGIAN,
    LANGUAGE_FINNISH,
    LANGUAGE_RUSSIAN,
    LANGUAGE_UKRAINIAN,
    LANGUAGE_POLISH,
    LANGUAGE_INDONESIAN,
    LANGUAGE_VIETNAMESE
} Language;

typedef enum Orientation {
    ORIENTATION_LANDSCAPE,
    ORIENTATION_PORTRAIT,
    ORIENTATION_PORTRAIT_FLIPPED
} Orientation;

typedef enum SettingOption {
    OPTION_BATTERY,
    OPTION_VOLUME_KEYS,
    OPTION_ROCKER,
    OPTION_MENU_KEY,
    OPTION_ACCENT,
    OPTION_HIGHLIGHT,
    OPTION_COVER_ORDER,
    OPTION_ARTIST_VIEW,
    OPTION_COVER_FLOW_COVERS,
    OPTION_ANIMATION_SPEED,
    OPTION_CLOCK,
    OPTION_TRANSITION_LENGTH,
    OPTION_USB_PROMPT,
    OPTION_LISTEN_HISTORY,
    OPTION_TIME_ZONE,
    OPTION_THEME,
    OPTION_LYRICS,
    OPTION_FOLDER_VIEW,
    OPTION_HOME_MENU,
    OPTION_STATUS_BAR,
    OPTION_POWER_ON,
    OPTION_NOW_PLAYING_FACE,
    OPTION_REPLAY_GAIN,
    OPTION_PLAY_MODE_ICONS,
    OPTION_MUSIC_MENU,
    OPTION_MUSIC_MENU_EXTRA,
    SETTINGS_OPTION_COUNT
} SettingOption;

enum {
    CLOCK_OFF,
    CLOCK_ON
};

enum {
    PLAY_MODE_ICONS_OFF,
    PLAY_MODE_ICONS_ON
};

enum {
    TIME_ZONE_UNSET = 0,
    TIME_ZONE_OPTION_COUNT = 106
};

enum {
    COVER_FLOW_FIVE_COVERS,
    COVER_FLOW_THREE_COVERS
};

typedef enum PowerMode {
    POWER_MODE_BATTERY_SAVER,
    POWER_MODE_NORMAL,
    POWER_MODE_MAX_PERFORMANCE,
    POWER_MODE_COUNT
} PowerMode;

typedef enum AnimationSpeed {
    ANIMATION_NORMAL,
    ANIMATION_SLOWER,
    ANIMATION_FASTER,
    ANIMATION_OFF,
    ANIMATION_SPEED_COUNT
} AnimationSpeed;

enum {
    USB_PROMPT_ON,
    USB_PROMPT_OFF
};

enum {
    LISTEN_HISTORY_ON,
    LISTEN_HISTORY_OFF
};

enum {
    THEME_DARK,
    THEME_LIGHT,
    THEME_FJORD,
    THEME_DUSK,
    THEME_NEON,
    THEME_PHOSPHOR,
    THEME_PAPER,
    THEME_OLIVE,
    THEME_HIGH_CONTRAST,
    THEME_CASSETTE,
    THEME_VU_METERS,
    THEME_TURNTABLE,
    THEME_LCD,
    THEME_COUNT
};

enum {
    NP_FACE_STANDARD,
    NP_FACE_CASSETTE,
    NP_FACE_VU_METERS,
    NP_FACE_TURNTABLE,
    NP_FACE_LCD,
    NP_FACE_COUNT,
    NP_FACE_OPTION_SLOTS = 8
};

enum {
    LYRICS_ON,
    LYRICS_OFF
};

enum {
    STATUS_BAR_STANDARD,
    STATUS_BAR_LARGE
};

enum {
    POWER_ON_PRESS,
    POWER_ON_HOLD
};

enum {
    REPLAY_GAIN_OFF,
    REPLAY_GAIN_TRACK,
    REPLAY_GAIN_ALBUM,
    REPLAY_GAIN_COUNT
};

enum {
    VOLUME_KEYS_NORMAL,
    VOLUME_KEYS_SWAPPED,
    VOLUME_KEYS_VOLUME_ONLY,
    VOLUME_KEYS_LISTS_ONLY,
    VOLUME_KEYS_COUNT
};

typedef enum RockerMode {
    ROCKER_VOLUME_SKIP,
    ROCKER_SKIP_VOLUME,
    ROCKER_VOLUME_SEEK,
    ROCKER_MODE_COUNT
} RockerMode;
typedef enum ButtonAction {
    BUTTON_ACTION_DEFAULT,
    BUTTON_ACTION_NONE,
    BUTTON_ACTION_PLAY_PAUSE,
    BUTTON_ACTION_UP_NEXT,
    BUTTON_ACTION_AB_REPEAT,
    BUTTON_ACTION_NEXT,
    BUTTON_ACTION_PREVIOUS,
    BUTTON_ACTION_VOLUME_UP,
    BUTTON_ACTION_VOLUME_DOWN,
    BUTTON_ACTION_HOME,
    BUTTON_ACTION_SEEK_FORWARD,
    BUTTON_ACTION_SEEK_BACK,
    BUTTON_ACTION_GAIN_TOGGLE,
    BUTTON_ACTION_FAVORITE_ALBUM,
    BUTTON_ACTION_COUNT
} ButtonAction;
typedef enum PlaybackButton {
    PLAYBACK_VOLUME_UP_TAP,
    PLAYBACK_VOLUME_UP_HOLD,
    PLAYBACK_VOLUME_DOWN_TAP,
    PLAYBACK_VOLUME_DOWN_HOLD,
    PLAYBACK_PLAY_TAP,
    PLAYBACK_PLAY_HOLD,
    PLAYBACK_MENU_TAP,
    PLAYBACK_MENU_HOLD,
    PLAYBACK_BUTTON_COUNT
} PlaybackButton;

enum {
    ACCENT_COUNT = 8,
    MENU_KEY_NEXT = 1,
    SETTINGS_HOME_MENU_ROWS = 7,
    SETTINGS_MUSIC_MENU_ROWS = 9,
    SETTINGS_MENU_ROWS = SETTINGS_HOME_MENU_ROWS + SETTINGS_MUSIC_MENU_ROWS
};

enum {
    GAIN_LEVEL_COUNT = GAIN_HIGH + 1,
    OUTPUT_JACK_COUNT = OUTPUT_BALANCED + 1,
    START_SCREEN_COUNT = START_ALL_SONGS + 1,
    USB_MODE_COUNT = USB_MODE_MTP + 1,
    ORIENTATION_COUNT = ORIENTATION_PORTRAIT_FLIPPED + 1,
    LANGUAGE_COUNT = LANGUAGE_VIETNAMESE + 1,
    SETTINGS_BRIGHTNESS_MIN = 1,
    SETTINGS_BRIGHTNESS_MAX = 10,
    SETTINGS_VOLUME_MAX = 50,
    SETTINGS_DEFAULT_SAFE_START_VOLUME = 20,
    SETTINGS_DEFAULT_DAC_VOLUME = 30,
    DAC_FILTER_COUNT = 5,
    SETTINGS_BALANCE_STEPS = 25,
    SETTINGS_BALANCE_CENTER = 12,
    SCREEN_TIMEOUT_OPTION_COUNT = 7,
    SLEEP_TIMER_OPTION_COUNT = 7,
    AUTO_OFF_OPTION_COUNT = 4,
    SETTINGS_V8_FILE_SIZE = 32,
    SETTINGS_V11_FILE_SIZE = 50,
    SETTINGS_BUTTONS_FIELD = 48,
    TRANSITION_LENGTH_OPTION_COUNT = 7,
    SETTINGS_DEFAULT_TRANSITION_LENGTH = 2,
    CROSSFEED_LEVEL_COUNT = 4,
    STEREO_WIDTH_COUNT = 4,
    SETTINGS_V14_FILE_SIZE = 60,
    SETTINGS_FILE_SIZE = 64
};

typedef struct Settings {
    uint8_t brightness;
    uint8_t screen_timeout;
    GainLevel gain;
    OutputJack output;
    StartScreen start_screen;
    ShuffleMode shuffle;
    RepeatMode repeat;
    uint8_t volume;
    uint8_t auto_off;
    UsbMode usb_mode;
    uint8_t dac_volume;
    Orientation orientation;
    Language language;
    uint8_t filter;
    uint8_t balance;
    bool safe_start_volume;
    uint8_t safe_start_volume_level;
    bool rewind_on_resume;
    bool resume_on_replug;
    uint8_t crossfeed;
    uint8_t stereo_width;
    bool reverse_stereo;
    bool fade_transitions;
    PowerMode power_mode;
    uint8_t button_actions[PLAYBACK_BUTTON_COUNT];
    uint8_t options[SETTINGS_OPTION_COUNT];
} Settings;

extern const uint8_t LANGUAGE_PACK_SLOTS[LANGUAGE_COUNT];
extern const uint8_t SETTINGS_TRANSITION_TENTHS[TRANSITION_LENGTH_OPTION_COUNT];

Settings settings_defaults(void);
uint32_t settings_timeout_option_seconds(int option);
uint32_t settings_sleep_option_minutes(int option);
uint32_t settings_screen_timeout_ms(const Settings *settings);
uint32_t settings_auto_off_option_minutes(int option);
uint32_t settings_auto_off_ms(const Settings *settings);
uint16_t settings_option_count(SettingOption option);
uint32_t settings_animation_ms(const uint8_t *options, uint32_t normal_ms);
bool settings_animations_on(const uint8_t *options);
uint8_t settings_safe_start_volume(const Settings *settings, uint8_t volume);
uint8_t settings_transition_tenths(const Settings *settings);
bool settings_menu_row_hidden(const uint8_t *options, int row);
void settings_menu_row_toggle(uint8_t *options, int row);
void settings_encode(const Settings *settings, uint8_t *bytes);
bool settings_decode(const uint8_t *bytes, uint32_t length, Settings *settings);
ButtonAction settings_default_button_action(PlaybackButton button);
ButtonAction settings_button_action(const Settings *settings, PlaybackButton button);
