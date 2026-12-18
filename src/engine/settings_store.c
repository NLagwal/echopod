#include "engine/settings_store.h"

#include "hal/audio.h"
#include "hal/display.h"
#include "hal/storage.h"
#include "hal/system.h"

const char SETTINGS_STORE_PATH[] = "/.echo/settings.bin";
const char SETTINGS_BUTTONS_PATH[] = "/.echo/buttons.bin";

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

static bool same_bytes_for(const uint8_t *first, const uint8_t *second, uint32_t length)
{
    for (uint32_t index = 0; index < length; index++) {
        if (first[index] != second[index]) {
            return false;
        }
    }
    return true;
}

static void remember_for(uint8_t *saved, const uint8_t *bytes, uint32_t length)
{
    for (uint32_t index = 0; index < length; index++) {
        saved[index] = bytes[index];
    }
}

void settings_store_load(SettingsStore *store)
{
    uint8_t bytes[SETTINGS_FILE_SIZE] = {0};
    store->has_saved = false;
    if (settings_decode(bytes, read_store_file(SETTINGS_STORE_PATH, bytes, SETTINGS_FILE_SIZE),
                        &store->settings)) {
        remember_for(store->saved, bytes, SETTINGS_FILE_SIZE);
        store->has_saved = true;
    } else {
        store->settings = settings_defaults();
    }
    uint8_t buttons[SETTINGS_BUTTONS_FILE_SIZE] = {0};
    store->has_saved_buttons = false;
    if (settings_buttons_decode(
            buttons, read_store_file(SETTINGS_BUTTONS_PATH, buttons, SETTINGS_BUTTONS_FILE_SIZE),
            &store->settings)) {
        remember_for(store->saved_buttons, buttons, SETTINGS_BUTTONS_FILE_SIZE);
        store->has_saved_buttons = true;
    }
}

bool settings_store_save(SettingsStore *store)
{
    uint8_t bytes[SETTINGS_FILE_SIZE];
    settings_encode(&store->settings, bytes);
    if (!store->has_saved || !same_bytes_for(bytes, store->saved, SETTINGS_FILE_SIZE)) {
        if (!hal_file_write(SETTINGS_STORE_PATH, bytes, sizeof bytes)) {
            return false;
        }
        remember_for(store->saved, bytes, SETTINGS_FILE_SIZE);
        store->has_saved = true;
    }
    uint8_t buttons[SETTINGS_BUTTONS_FILE_SIZE];
    settings_buttons_encode(&store->settings, buttons);
    bool customised = false;
    for (int index = 0; index < PLAYBACK_BUTTON_COUNT; index++) {
        if (settings_button_action(&store->settings, (PlaybackButton)index) !=
            BUTTON_ACTION_DEFAULT) {
            customised = true;
        }
    }
    if ((store->has_saved_buttons || customised) &&
        (!store->has_saved_buttons ||
         !same_bytes_for(buttons, store->saved_buttons, SETTINGS_BUTTONS_FILE_SIZE))) {
        if (!hal_file_write(SETTINGS_BUTTONS_PATH, buttons, sizeof buttons)) {
            return false;
        }
        remember_for(store->saved_buttons, buttons, SETTINGS_BUTTONS_FILE_SIZE);
        store->has_saved_buttons = true;
    }
    return true;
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
}

void settings_store_apply_hardware(const Settings *settings)
{
    hal_display_set_brightness(settings->brightness);
    hal_audio_set_gain(HAL_GAINS[settings->gain]);
    hal_audio_set_filter(settings->filter);
    hal_audio_set_balance(settings->balance);
    hal_audio_set_output(HAL_OUTPUTS[settings->output]);
    hal_audio_set_bluetooth_level(settings->options[OPTION_BLUETOOTH_LEVEL] ==
                                          BLUETOOTH_LEVEL_LOUDER
                                      ? HAL_AUDIO_BLUETOOTH_LOUDER
                                      : HAL_AUDIO_BLUETOOTH_STANDARD);
    hal_audio_set_replay_gain_mode((HalReplayGain)settings->options[OPTION_REPLAY_GAIN]);
    hal_system_set_usb_mode(HAL_USB_MODES[settings->usb_mode]);
    hal_system_set_dac_volume(settings->dac_volume);
    hal_system_set_usb_prompt(settings->options[OPTION_USB_PROMPT] == USB_PROMPT_ON);
}
