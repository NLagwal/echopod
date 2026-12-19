#include <string.h>

#include "check.h"
#include "default_theme.h"
#include "engine/settings_store.h"
#include "fake_hal.h"
#include "screens/power_modes_screen.h"

enum {
    START_MS = 1000
};

static SettingsStore store;
static PowerModesScreen modes;

static Screen *enter_modes(void)
{
    Screen *screen = power_modes_screen_init(
        &modes, (PowerModesConfig){.store = &store, .theme = &DEFAULT_THEME});
    screen->enter(screen->context, START_MS);
    return screen;
}

static Screen *open_modes(void)
{
    fake_hal_reset();
    store = (SettingsStore){.settings = settings_defaults()};
    return enter_modes();
}

static ScreenAction press(Key key)
{
    return modes.screen.handle_key(modes.screen.context,
                                   (KeyEvent){.key = key, .gesture = KEY_GESTURE_PRESS}, START_MS);
}

static void the_list_starts_on_the_current_mode(void)
{
    open_modes();
    CHECK_EQUAL(POWER_MODE_NORMAL, store.settings.power_mode);
    CHECK_EQUAL(POWER_MODE_NORMAL, modes.selected);
}

static void previous_and_next_stop_at_the_ends(void)
{
    open_modes();
    press(KEY_VOLUME_DOWN);
    press(KEY_VOLUME_DOWN);
    CHECK_EQUAL(POWER_MODE_BATTERY_SAVER, modes.selected);
    press(KEY_VOLUME_UP);
    press(KEY_VOLUME_UP);
    press(KEY_VOLUME_UP);
    CHECK_EQUAL(POWER_MODE_MAX_PERFORMANCE, modes.selected);
}

static void choosing_a_mode_saves_it_and_returns(void)
{
    open_modes();
    press(KEY_VOLUME_UP);
    ScreenAction action = press(KEY_PLAY);
    CHECK_EQUAL(SCREEN_ACTION_POP, action.type);
    CHECK_EQUAL(POWER_MODE_MAX_PERFORMANCE, store.settings.power_mode);
    uint32_t size = 0;
    const uint8_t *bytes = fake_hal_file_bytes(SETTINGS_STORE_PATH, &size);
    Settings decoded;
    CHECK(bytes != NULL && settings_decode(bytes, size, &decoded));
    CHECK_EQUAL(POWER_MODE_MAX_PERFORMANCE, decoded.power_mode);
    enter_modes();
    CHECK_EQUAL(POWER_MODE_MAX_PERFORMANCE, modes.selected);
    press(KEY_VOLUME_DOWN);
    press(KEY_VOLUME_DOWN);
    CHECK_EQUAL(SCREEN_ACTION_POP, press(KEY_PLAY).type);
    CHECK_EQUAL(POWER_MODE_BATTERY_SAVER, store.settings.power_mode);
}

static void the_estimates_get_shorter_as_performance_rises(void)
{
    uint8_t audio = 0;
    uint8_t idle = 0;
    power_mode_estimate(POWER_MODE_BATTERY_SAVER, &audio, &idle);
    uint8_t audio_max = 0;
    uint8_t idle_max = 0;
    power_mode_estimate(POWER_MODE_MAX_PERFORMANCE, &audio_max, &idle_max);
    CHECK(audio > audio_max && audio_max > 0);
    CHECK(idle > idle_max && idle_max > 0);
    CHECK(strcmp("Battery saver", power_mode_name(POWER_MODE_BATTERY_SAVER)) == 0);
    CHECK(strcmp("Normal", power_mode_name(POWER_MODE_NORMAL)) == 0);
    CHECK(strcmp("Max performance", power_mode_name(POWER_MODE_MAX_PERFORMANCE)) == 0);
}

static void the_estimates_follow_the_battery_level(void)
{
    uint16_t audio = 0;
    uint16_t idle = 0;
    power_mode_remaining(POWER_MODE_BATTERY_SAVER, 100, true, &audio, &idle);
    CHECK_EQUAL(140, audio);
    CHECK_EQUAL(480, idle);
    power_mode_remaining(POWER_MODE_NORMAL, 50, true, &audio, &idle);
    CHECK_EQUAL(50, audio);
    CHECK_EQUAL(150, idle);
    power_mode_remaining(POWER_MODE_MAX_PERFORMANCE, 25, true, &audio, &idle);
    CHECK_EQUAL(17, audio);
    CHECK_EQUAL(40, idle);
    power_mode_remaining(POWER_MODE_NORMAL, 50, false, &audio, &idle);
    CHECK_EQUAL(100, audio);
    CHECK_EQUAL(300, idle);
    power_mode_remaining(POWER_MODE_NORMAL, 200, true, &audio, &idle);
    CHECK_EQUAL(100, audio);
    CHECK_EQUAL(300, idle);
}

static void back_leaves_without_changing_the_mode(void)
{
    open_modes();
    press(KEY_VOLUME_DOWN);
    CHECK_EQUAL(SCREEN_ACTION_POP, press(KEY_BACK).type);
    CHECK_EQUAL(POWER_MODE_NORMAL, store.settings.power_mode);
}

static PowerMode effective_mode;

static Screen *open_modes_with_effective(PowerMode saved, PowerMode effective)
{
    fake_hal_reset();
    store = (SettingsStore){.settings = settings_defaults()};
    store.settings.power_mode = saved;
    effective_mode = effective;
    Screen *screen = power_modes_screen_init(
        &modes, (PowerModesConfig){
                    .store = &store, .theme = &DEFAULT_THEME, .effective_mode = &effective_mode});
    screen->enter(screen->context, START_MS);
    return screen;
}

static void confirming_the_automatic_mode_keeps_the_saved_mode(void)
{
    open_modes_with_effective(POWER_MODE_NORMAL, POWER_MODE_BATTERY_SAVER);
    CHECK_EQUAL(POWER_MODE_BATTERY_SAVER, modes.selected);
    CHECK_EQUAL(SCREEN_ACTION_POP, press(KEY_PLAY).type);
    CHECK_EQUAL(POWER_MODE_NORMAL, store.settings.power_mode);
    enter_modes();
    CHECK_EQUAL(POWER_MODE_NORMAL, modes.selected);
}

static void choosing_another_mode_while_auto_saver_runs_saves_the_preference(void)
{
    open_modes_with_effective(POWER_MODE_MAX_PERFORMANCE, POWER_MODE_BATTERY_SAVER);
    press(KEY_VOLUME_UP);
    CHECK_EQUAL(POWER_MODE_NORMAL, modes.selected);
    CHECK_EQUAL(SCREEN_ACTION_POP, press(KEY_PLAY).type);
    CHECK_EQUAL(POWER_MODE_NORMAL, store.settings.power_mode);
    CHECK_EQUAL(POWER_MODE_BATTERY_SAVER, effective_mode);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_list_starts_on_the_current_mode),
        TEST_CASE(previous_and_next_stop_at_the_ends),
        TEST_CASE(choosing_a_mode_saves_it_and_returns),
        TEST_CASE(the_estimates_get_shorter_as_performance_rises),
        TEST_CASE(the_estimates_follow_the_battery_level),
        TEST_CASE(back_leaves_without_changing_the_mode),
        TEST_CASE(confirming_the_automatic_mode_keeps_the_saved_mode),
        TEST_CASE(choosing_another_mode_while_auto_saver_runs_saves_the_preference),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
