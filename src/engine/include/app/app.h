#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/frame_stats.h"
#include "core/strings.h"

void app_start(void);
void app_step(void);
void app_stop(void);
const FrameStats *app_frame_stats(void);
const char *app_screen_title(void);
int app_screen_depth(void);
void app_show_notice(const char *title, const char *message);
void app_wake(void);
struct ListenHistory;

void app_release_audio(void);
struct ListenHistory *app_history_to_export(void);
void app_remember_dac_volume(uint8_t level);

typedef enum AppDacState {
    APP_DAC_WAITING,
    APP_DAC_PAUSED,
    APP_DAC_PLAYING,
    APP_DAC_FAILED
} AppDacState;

typedef struct AppDacStatus {
    uint32_t sample_rate;
    uint32_t missed;
    uint32_t dropped;
    uint32_t repeated;
    uint32_t restarts;
    uint8_t bits;
    uint8_t volume;
    uint8_t max_volume;
    uint8_t battery_percent;
    AppDacState state;
    bool high_speed;
    bool battery_known;
    bool charging;
} AppDacStatus;

void app_dac_show(const AppDacStatus *status);

typedef enum AppDacKey {
    APP_DAC_KEY_NONE,
    APP_DAC_KEY_VOLUME_UP,
    APP_DAC_KEY_VOLUME_DOWN,
    APP_DAC_KEY_PLAY_PAUSE,
    APP_DAC_KEY_NEXT,
    APP_DAC_KEY_PREVIOUS,
    APP_DAC_KEY_LEAVE,
    APP_DAC_KEY_SCREEN
} AppDacKey;

uint32_t app_dac_keys_start(void);
AppDacKey app_dac_next_key(void);
void app_dac_keys_stop(void);
void app_choice_show(const char *title, const StringId *options, int count, int current);
int app_choice_step(void);
void app_choice_close(void);
void app_request_rescan(void);
void app_request_rescan_if_music_changed(void);
void app_show_splash(void);
bool app_charging(void);
bool app_idle(void);
void app_reload_settings_files(void);
