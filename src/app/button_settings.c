#include "button_settings.h"
#include "core/i18n.h"
#include "core/string_builder.h"
#include <stddef.h>
static const StringId ACTION_LABELS[BUTTON_ACTION_COUNT] = {
    STR_BUTTONS_ACTION_DEFAULT,     STR_OFF,
    STR_BUTTONS_ACTION_PLAY_PAUSE,  STR_MENU_UP_NEXT,
    STR_BUTTONS_ACTION_AB_REPEAT,   STR_SETTINGS_NEXT_TRACK,
    STR_BUTTONS_ACTION_PREVIOUS,    STR_BUTTONS_ACTION_VOLUME_UP,
    STR_BUTTONS_ACTION_VOLUME_DOWN, STR_BUTTONS_ACTION_HOME,
};
static void publish(ButtonSettings *buttons)
{
    if (buttons->config.changed != NULL) {
        buttons->config.changed(buttons->config.context, buttons->config.settings);
    }
}
static int current(const void *context)
{
    const ButtonEntry *entry = context;
    return entry->owner->config.settings->button_actions[entry->button];
}
static const char *value(const void *context)
{
    int action = current(context);
    if (action < 0 || action >= BUTTON_ACTION_COUNT) {
        action = BUTTON_ACTION_DEFAULT;
    }
    return i18n_text(ACTION_LABELS[action]);
}
static void choose(void *context, int action)
{
    ButtonEntry *entry = context;
    if (action < 0 || action >= BUTTON_ACTION_COUNT) {
        return;
    }
    Settings *settings = entry->owner->config.settings;
    settings->button_actions[entry->button] = (uint8_t)action;
    publish(entry->owner);
}
typedef struct ButtonLabel {
    StringId name;
    char sign;
    StringId suffix;
} ButtonLabel;
static const ButtonLabel LABELS[PLAYBACK_BUTTON_COUNT] = {
    {STR_MENU_VOLUME, '+', STR_BUTTONS_TAP}, {STR_MENU_VOLUME, '+', STR_BUTTONS_HOLD},
    {STR_MENU_VOLUME, '-', STR_BUTTONS_TAP}, {STR_MENU_VOLUME, '-', STR_BUTTONS_HOLD},
    {STR_BUTTONS_PLAY, 0, STR_BUTTONS_TAP},  {STR_BUTTONS_PLAY, 0, STR_BUTTONS_HOLD},
    {STR_BUTTONS_MENU, 0, STR_BUTTONS_TAP},  {STR_BUTTONS_MENU, 0, STR_BUTTONS_HOLD},
};
static void build_label(ButtonSettings *buttons, int index)
{
    const ButtonLabel *label = &LABELS[index];
    StringBuilder builder = string_builder_make(buttons->labels[index], BUTTON_LABEL_BYTES);
    string_builder_append(&builder, i18n_text(label->name));
    if (label->sign != 0) {
        string_builder_append_char(&builder, label->sign);
    }
    string_builder_append_char(&builder, ' ');
    string_builder_append(&builder, i18n_text(label->suffix));
}
static ScreenAction open(void *context)
{
    ButtonEntry *entry = context;
    ButtonSettings *buttons = entry->owner;
    ChoiceConfig choice = {.title = buttons->labels[entry->button],
                           .options = NULL,
                           .option_ids = ACTION_LABELS,
                           .option_count = BUTTON_ACTION_COUNT,
                           .current = current,
                           .choose = choose,
                           .context = entry,
                           .theme = buttons->config.theme};
    return screen_action_push(choice_screen_init(&buttons->choice, choice));
}
static ScreenAction reset(void *context)
{
    ButtonSettings *buttons = context;
    Settings *settings = buttons->config.settings;
    for (int index = 0; index < PLAYBACK_BUTTON_COUNT; index++) {
        settings->button_actions[index] = (uint8_t)BUTTON_ACTION_DEFAULT;
    }
    publish(buttons);
    return screen_action_none();
}
Screen *button_settings_init(ButtonSettings *buttons, ButtonSettingsConfig config)
{
    buttons->config = config;
    for (int index = 0; index < PLAYBACK_BUTTON_COUNT; index++) {
        build_label(buttons, index);
        buttons->entries[index] = (ButtonEntry){.owner = buttons, .button = (PlaybackButton)index};
        buttons->items[BUTTON_ROW_FIRST + index] = (MenuItem){.label = buttons->labels[index],
                                                              .select = open,
                                                              .context = &buttons->entries[index],
                                                              .value = value,
                                                              .opens = true};
    }
    buttons->items[BUTTON_ROW_RESET] =
        (MenuItem){.label = i18n_text(STR_BUTTONS_RESET), .select = reset, .context = buttons};
    MenuConfig menu = {.title = i18n_text(STR_SETTINGS_BUTTONS),
                       .items = buttons->items,
                       .item_count = BUTTON_ROW_COUNT,
                       .theme = config.theme};
    return menu_screen_init(&buttons->menu, menu);
}
