#include <string.h>

#include "check.h"
#include "screens/charge_screen.h"

static bool text_is(HalBattery battery, const char *expected)
{
    char text[64];
    charge_screen_text(battery, text, sizeof text);
    return strcmp(expected, text) == 0;
}

static void a_known_charging_battery_shows_its_percentage(void)
{
    CHECK(text_is((HalBattery){.known = true, .percent = 42, .usb_power = true, .charging = true},
                  "Charging 42%"));
    CHECK(text_is((HalBattery){.known = true, .percent = 120, .usb_power = true, .charging = true},
                  "Charging 100%"));
}

static void a_full_battery_on_usb_shows_charged(void)
{
    CHECK(text_is((HalBattery){.known = true, .percent = 100, .usb_power = true}, "Charged"));
}

static void an_unknown_gauge_shows_charging(void)
{
    CHECK(text_is((HalBattery){.usb_power = true, .charging = true}, "Charging"));
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(a_known_charging_battery_shows_its_percentage),
        TEST_CASE(a_full_battery_on_usb_shows_charged),
        TEST_CASE(an_unknown_gauge_shows_charging),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
