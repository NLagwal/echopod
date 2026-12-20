#include "engine/settings_store.h"

#include "core/hash.h"
#include "hal/audio.h"
#include "hal/display.h"
#include "hal/storage.h"
#include "hal/system.h"

const char SETTINGS_STORE_PATH[] = "/.echo/settings.bin";

static const HalAudioGain HAL_GAINS[GAIN_LEVEL_COUNT] = {HAL_AUDIO_GAIN_LOW, HAL_AUDIO_GAIN_HIGH};
static const HalAudioOutput HAL_OUTPUTS[OUTPUT_JACK_COUNT] = {
    HAL_AUDIO_OUTPUT_AUTO, HAL_AUDIO_OUTPUT_SINGLE_ENDED, HAL_AUDIO_OUTPUT_BALANCED};
static const HalUsbMode HAL_USB_MODES[USB_MODE_COUNT] = {HAL_USB_MODE_STORAGE, HAL_USB_MODE_DAC,
                                                         HAL_USB_MODE_MTP};

static uint32_t read_store_file(const char *path, uint8_t *bytes, uint32_t capacity)
{
    HalFile file;
    if (!hal_file_open(&file, path)) {
        return 0;
    }
    uint32_t length = file.size < capacity ? file.size : capacity;
    if (!hal_file_read(file, 0, bytes, length)) {
        length = 0;
    }
    hal_file_close(&file);
    return length;
}

static uint32_t bytes_hash(const uint8_t *bytes, uint32_t length)
{
    return hash_update(HASH_START, bytes, length);
}

void settings_store_load(SettingsStore *store)
{
    uint8_t bytes[SETTINGS_FILE_SIZE] = {0};
    store->has_saved = false;
    if (settings_decode(bytes, read_store_file(SETTINGS_STORE_PATH, bytes, SETTINGS_FILE_SIZE),
                        &store->settings)) {
        store->saved_hash = bytes_hash(bytes, SETTINGS_FILE_SIZE);
        store->has_saved = true;
    } else {
        store->settings = settings_defaults();
    }
}

bool settings_store_save_candidate(SettingsStore *store, const Settings *settings)
{
    uint8_t bytes[SETTINGS_FILE_SIZE];
    settings_encode(settings, bytes);
    uint32_t hash = bytes_hash(bytes, SETTINGS_FILE_SIZE);
    if (!store->has_saved || hash != store->saved_hash) {
        if (!hal_file_write(SETTINGS_STORE_PATH, bytes, sizeof bytes)) {
            return false;
        }
        store->saved_hash = hash;
        store->has_saved = true;
    }
    store->settings = *settings;
    return true;
}

bool settings_store_save(SettingsStore *store)
{
    return settings_store_save_candidate(store, &store->settings);
}

void settings_store_capture(SettingsStore *store, PlayerStatus playback)
{
    store->settings.volume = playback.volume;
    store->settings.shuffle = playback.shuffle;
    store->settings.repeat = playback.repeat;
}

void settings_store_restore_playback(const SettingsStore *store, Player *player, uint32_t seed)
{
    const Settings *settings = &store->settings;
    player_change_volume(player, (int)settings->volume - (int)player_status(player).volume);
    player_set_shuffle(player, settings->shuffle, seed);
    player_set_repeat(player, settings->repeat);
    player->rewind_on_resume = settings->rewind_on_resume;
    player->resume_on_replug = settings->resume_on_replug;
}

void settings_store_apply_hardware(const Settings *settings)
{
    hal_display_set_brightness(settings->brightness);
    hal_audio_set_gain(HAL_GAINS[settings->gain]);
    hal_audio_set_filter(settings->filter);
    hal_audio_set_balance(settings->balance);
    hal_audio_set_output(HAL_OUTPUTS[settings->output]);
    hal_audio_set_crossfeed(settings->crossfeed);
    hal_audio_set_stereo(settings->stereo_width, settings->reverse_stereo);
    hal_audio_set_transition(settings->fade_transitions, settings_transition_tenths(settings));
    hal_audio_set_replay_gain_mode((HalReplayGain)settings->options[OPTION_REPLAY_GAIN]);
    hal_system_set_usb_mode(HAL_USB_MODES[settings->usb_mode]);
    hal_system_set_dac_volume(settings->dac_volume);
    hal_system_set_usb_prompt(settings->options[OPTION_USB_PROMPT] == USB_PROMPT_ON);
}
