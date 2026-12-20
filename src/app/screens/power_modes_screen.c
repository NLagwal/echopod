#include "power_modes_screen.h"

#include <stddef.h>

#include "core/i18n.h"
#include "core/string_builder.h"
#include "hal/power.h"
#include "ui/box.h"
#include "ui/header.h"
#include "ui/label.h"
#include "ui/navigation.h"

enum {
    ESTIMATE_CAPACITY = 64,
    NUMBER_CAPACITY = 8,
    CHECK_CAPACITY = 16
};

static const StringId MODE_NAMES[POWER_MODE_COUNT] = {
    STR_POWER_MODE_BATTERY_SAVER, STR_POWER_MODE_NORMAL, STR_POWER_MODE_MAX_PERFORMANCE};

static const uint8_t AUDIO_HOURS[POWER_MODE_COUNT] = {14, 10, 7};
static const uint8_t IDLE_HOURS[POWER_MODE_COUNT] = {48, 30, 16};

const char *power_mode_name(PowerMode mode)
{
    return (unsigned)mode < POWER_MODE_COUNT ? i18n_text(MODE_NAMES[mode]) : "";
}

static PowerMode active_mode(const PowerModesScreen *screen)
{
    return screen->config.effective_mode != NULL ? *screen->config.effective_mode
                                                 : screen->config.store->settings.power_mode;
}

void power_mode_estimate(PowerMode mode, uint8_t *audio_hours, uint8_t *idle_hours)
{
    unsigned index = (unsigned)mode < POWER_MODE_COUNT ? (unsigned)mode : POWER_MODE_NORMAL;
    *audio_hours = AUDIO_HOURS[index];
    *idle_hours = IDLE_HOURS[index];
}

void power_mode_remaining(PowerMode mode, uint8_t percent, bool known, uint16_t *audio_tenths,
                          uint16_t *idle_tenths)
{
    unsigned index = (unsigned)mode < POWER_MODE_COUNT ? (unsigned)mode : POWER_MODE_NORMAL;
    uint32_t charge = known ? percent : 100u;
    charge = charge > 100u ? 100u : charge;
    *audio_tenths = (uint16_t)((uint32_t)AUDIO_HOURS[index] * charge * 10u / 100u);
    *idle_tenths = (uint16_t)((uint32_t)IDLE_HOURS[index] * charge * 10u / 100u);
}

static void append_hours(StringBuilder *builder, uint16_t tenths)
{
    string_builder_append_unsigned(builder, (uint32_t)(tenths / 10u));
    if (tenths % 10u != 0u) {
        string_builder_append_char(builder, '.');
        string_builder_append_unsigned(builder, (uint32_t)(tenths % 10u));
    }
}

static void format_estimate(char *text, size_t capacity, PowerMode mode, uint8_t percent,
                            bool known)
{
    uint16_t audio = 0;
    uint16_t idle = 0;
    power_mode_remaining(mode, percent, known, &audio, &idle);
    char audio_text[NUMBER_CAPACITY];
    char idle_text[NUMBER_CAPACITY];
    StringBuilder audio_builder = string_builder_make(audio_text, sizeof audio_text);
    StringBuilder idle_builder = string_builder_make(idle_text, sizeof idle_text);
    append_hours(&audio_builder, audio);
    append_hours(&idle_builder, idle);
    const char *arguments[] = {audio_text, idle_text};
    StringBuilder builder = string_builder_make(text, capacity);
    i18n_format(&builder, STR_POWER_ESTIMATE, arguments, 2);
}

static void draw_row(const PowerModesScreen *screen, Canvas *canvas, Rect content, int index,
                     uint8_t percent, bool known)
{
    const Theme *theme = screen->config.theme;
    int height = content.height / POWER_MODE_COUNT;
    Rect row = {content.x, content.y + index * height, content.width, height};
    bool selected = index == screen->selected;
    bool active = (int)active_mode(screen) == index;
    if (selected) {
        box_draw(canvas, theme->colors, theme_selection_box(theme), row);
    }
    Color ink = selected ? theme_selected_text(theme) : theme->colors->text;
    Color soft = selected ? theme_selected_text(theme) : theme->colors->text_secondary;
    const Font *title_font = theme->fonts.body;
    const Font *small_font = theme->fonts.small;
    int gap = 2;
    int block = font_line_height(title_font) + gap + font_line_height(small_font);
    int top = row.y + (row.height - block) / 2;
    int padding = theme->metrics.padding;
    int check_width = text_width(small_font, "\xE2\x9C\x93");
    int reserved = active ? check_width + gap : 0;
    Rect title_area = {row.x + padding, top, row.width - 2 * padding - reserved,
                       font_line_height(title_font)};
    label_draw(canvas, (TextStyle){title_font, ink},
               (Label){title_area, power_mode_name((PowerMode)index)});
    char estimate[ESTIMATE_CAPACITY];
    format_estimate(estimate, sizeof estimate, (PowerMode)index, percent, known);
    Rect estimate_area = {row.x + padding, top + font_line_height(title_font) + gap,
                          row.width - 2 * padding, font_line_height(small_font)};
    label_draw(canvas, (TextStyle){small_font, soft}, (Label){estimate_area, estimate});
    if (active) {
        Rect check_area = {row.x + row.width - padding - check_width, top, check_width,
                           font_line_height(title_font)};
        label_draw(canvas, (TextStyle){small_font, ink}, (Label){check_area, "\xE2\x9C\x93"});
    }
}

static void draw(void *context, Canvas *canvas)
{
    const PowerModesScreen *screen = context;
    const Theme *theme = screen->config.theme;
    header_draw(canvas, theme, i18n_text(STR_POWER_MODES_TITLE));
    Rect content = theme_content_area(theme);
    HalBattery battery = hal_power_battery();
    for (int index = 0; index < POWER_MODE_COUNT; index++) {
        draw_row(screen, canvas, content, index, battery.percent, battery.known);
    }
}

static void choose_mode(PowerModesScreen *screen)
{
    PowerMode mode = (PowerMode)screen->selected;
    if (screen->config.store->settings.power_mode == mode || active_mode(screen) == mode) {
        return;
    }
    Settings next = screen->config.store->settings;
    next.power_mode = mode;
    if (!settings_store_save_candidate(screen->config.store, &next)) {
        return;
    }
    settings_store_apply_hardware(&screen->config.store->settings);
    if (screen->config.toast != NULL) {
        toast_show(screen->config.toast, power_mode_name(mode), screen->now_ms);
    }
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    PowerModesScreen *screen = context;
    screen->now_ms = now_ms;
    switch (navigation_from_key(event).intent) {
    case NAVIGATION_PREVIOUS:
        if (screen->selected > 0) {
            screen->selected--;
        }
        break;
    case NAVIGATION_NEXT:
        if (screen->selected + 1 < POWER_MODE_COUNT) {
            screen->selected++;
        }
        break;
    case NAVIGATION_SELECT:
        choose_mode(screen);
        return screen_action_pop();
    case NAVIGATION_BACK:
        return screen_action_pop();
    case NAVIGATION_HOME:
        return screen_action_pop_to_root();
    case NAVIGATION_OPTIONS:
    case NAVIGATION_NONE:
        break;
    }
    return screen_action_none();
}

static void enter(void *context, uint32_t now_ms)
{
    PowerModesScreen *screen = context;
    screen->now_ms = now_ms;
    screen->selected = (int)active_mode(screen);
}

Screen *power_modes_screen_init(PowerModesScreen *screen, PowerModesConfig config)
{
    screen->config = config;
    screen->selected = (int)active_mode(screen);
    screen->now_ms = 0;
    screen->screen = (Screen){
        .title = i18n_text(STR_POWER_MODES_TITLE),
        .context = screen,
        .enter = enter,
        .handle_key = handle_key,
        .draw = draw,
    };
    return &screen->screen;
}
