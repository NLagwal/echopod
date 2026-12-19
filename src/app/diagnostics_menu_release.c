#include "app_screens.h"

#include <stddef.h>

#include "core/i18n.h"
#include "core/resident.h"
#include "diagnostics_rows.h"

enum {
    RELEASE_DIAGNOSTICS_COUNT = 14
};

ECHO_STARTUP_HELPER static MenuItem value_item(StringId label,
                                               const char *(*value)(const void *context))
{
    return (MenuItem){.label = i18n_text(label), .select = NULL, .context = NULL, .value = value};
}

void diagnostics_menu_build(AppScreens *screens, AppOptions *options, const Theme *theme)
{
    (void)options;
    MenuItem *items = screens->diagnostics_items;
    items[0] = value_item(STR_DIAG_FIRMWARE, diagnostics_row_firmware);
    items[1] = value_item(STR_DIAG_BATTERY, diagnostics_row_battery);
    items[2] = value_item(STR_DIAG_LAST_START, diagnostics_row_start);
    items[3] = value_item(STR_DIAG_LAST_STEP, diagnostics_row_last_step);
    items[4] = value_item(STR_DIAG_LAST_BATTERY, diagnostics_row_last_battery);
    items[5] = value_item(STR_DIAG_LAST_USB, diagnostics_row_usb_last);
    items[6] = value_item(STR_DIAG_USB_ERRORS, diagnostics_row_usb_errors);
    items[7] = value_item(STR_DIAG_JACK_SINGLE_ENDED, diagnostics_row_jack_single_ended);
    items[8] = value_item(STR_DIAG_JACK_BALANCED, diagnostics_row_jack_balanced);
    items[9] = value_item(STR_DIAG_PANEL, diagnostics_row_panel);
    items[10] = value_item(STR_DIAG_LAST_UPDATE, diagnostics_row_last_update);
    items[11] = value_item(STR_DIAG_LAST_STACK, diagnostics_row_last_stack);
    items[12] = value_item(STR_DIAG_STACK, diagnostics_row_stack);
    items[13] = value_item(STR_DIAG_POWER, diagnostics_row_power);
    app_screens_build_menu(&screens->diagnostics, i18n_text(STR_DIAG_TITLE), items,
                           RELEASE_DIAGNOSTICS_COUNT, theme);
}
