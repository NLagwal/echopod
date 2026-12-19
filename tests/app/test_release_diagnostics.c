#include <string.h>

#include "app_screens.h"
#include "check.h"
#include "default_theme.h"
#include "fake_hal.h"
#include "hal/system.h"

static AppScreens screens;
static AppOptions options;

static const MenuConfig *built(void)
{
    memset(&screens, 0, sizeof screens);
    diagnostics_menu_build(&screens, &options, &DEFAULT_THEME);
    return &screens.diagnostics.config;
}

static bool has_row(const MenuConfig *menu, const char *label)
{
    for (int index = 0; index < menu->item_count; index++) {
        if (strcmp(menu->items[index].label, label) == 0) {
            return true;
        }
    }
    return false;
}

static void the_release_menu_keeps_only_safe_status_rows(void)
{
    static const char *const SAFE[] = {"Firmware",     "Battery",  "Last start",  "Last step",
                                       "Last battery", "Last USB", "USB errors",  "Jack 3.5",
                                       "Jack 4.4",     "Panel",    "Last update", "Last stack",
                                       "Stack",        "Power"};
    const MenuConfig *menu = built();
    CHECK_EQUAL(14, menu->item_count);
    for (size_t index = 0; index < sizeof SAFE / sizeof SAFE[0]; index++) {
        CHECK(has_row(menu, SAFE[index]));
    }
}

static void the_release_menu_has_no_developer_actions(void)
{
    static const char *const DEVELOPER[] = {
        "Key test",   "Frame time",    "CPU clock", "Boot hold",     "Power taps", "LPC accel",
        "Clock",      "Savings",       "Test tone", "DMA tone",      "Tone 192k",  "Tone 176k",
        "Stall test", "Watchdog test", "Core 1",    "Core 1 decode", "High RAM",   "Bluetooth"};
    const MenuConfig *menu = built();
    for (size_t index = 0; index < sizeof DEVELOPER / sizeof DEVELOPER[0]; index++) {
        CHECK(!has_row(menu, DEVELOPER[index]));
    }
}

static void every_value_row_reads_without_a_selection(void)
{
    const MenuConfig *menu = built();
    for (int index = 0; index < menu->item_count; index++) {
        const MenuItem *item = &menu->items[index];
        CHECK(!item->opens);
        CHECK(item->select == NULL);
        CHECK(item->value != NULL);
        CHECK(item->value(item->context) != NULL);
    }
}

static void the_power_row_reads_the_hal(void)
{
    fake_hal_reset();
    const MenuConfig *menu = built();
    const MenuItem *power = NULL;
    for (int index = 0; index < menu->item_count; index++) {
        if (strcmp(menu->items[index].label, "Power") == 0) {
            power = &menu->items[index];
        }
    }
    CHECK(power != NULL);
    CHECK(strcmp("24 MHz s0% c0% pdac u0 d0", power->value(power->context)) == 0);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_release_menu_keeps_only_safe_status_rows),
        TEST_CASE(the_release_menu_has_no_developer_actions),
        TEST_CASE(every_value_row_reads_without_a_selection),
        TEST_CASE(the_power_row_reads_the_hal),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
