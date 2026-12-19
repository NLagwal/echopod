#include "dac_screen.h"

#include "core/i18n.h"
#include "core/string_builder.h"
#include "ui/backdrop.h"
#include "ui/box.h"
#include "ui/header.h"
#include "ui/icons.h"
#include "ui/label.h"

enum {
    CARD_GAP = 8,
    CARD_PADDING = 10,
    LINE_GAP = 4,
    BATTERY_WIDTH = 28,
    BATTERY_HEIGHT = 14,
    BATTERY_NUB_WIDTH = 3,
    BATTERY_NUB_HEIGHT = 6,
    BATTERY_INSET = 2,
    BAR_HEIGHT = 8,
    TEXT_CAPACITY = 40,
    RATE_CAPACITY = 20,
    NUMBER_CAPACITY = 12,
    STATUS_ICON_SIZE = 10,
    FULL_PERCENT = 100,
    LOW_BATTERY_PERCENT = 15,
    HZ_PER_KHZ = 1000,
    TENTHS_PER_KHZ = 100
};

static const char DAC_TITLE[] = "USB DAC";
static const char HIGH_SPEED_TEXT[] = "USB 2.0 HS";
static const char FULL_SPEED_TEXT[] = "USB 2.0";

static const Font *font_or(const Font *font, const Font *fallback)
{
    return font != NULL ? font : fallback;
}
static void rate_text(uint32_t rate, char *text, size_t capacity)
{
    StringBuilder builder = string_builder_make(text, capacity);
    string_builder_append_unsigned(&builder, rate / HZ_PER_KHZ);
    uint32_t rest = rate % HZ_PER_KHZ;
    if (rest != 0) {
        string_builder_append_char(&builder, '.');
        string_builder_append_unsigned(&builder, rest / TENTHS_PER_KHZ);
    }
    string_builder_append(&builder, " kHz");
}

static void bits_text(uint8_t bits, char *text, size_t capacity)
{
    StringBuilder builder = string_builder_make(text, capacity);
    string_builder_append_unsigned(&builder, bits);
    string_builder_append(&builder, "-bit");
}

static void draw_right(Canvas *canvas, const Font *font, Color color, Rect bounds, const char *text)
{
    int width = text_width(font, text);
    Rect area = {bounds.x + bounds.width - width, bounds.y, width, bounds.height};
    label_draw(canvas, (TextStyle){.font = font, .color = color},
               (Label){.area = area, .text = text});
}

static void draw_battery(Canvas *canvas, const Theme *theme, Rect area, const AppDacStatus *status)
{
    Color outline = status->battery_known ? theme->colors->text : theme->colors->text_secondary;
    Rect body = {area.x, area.y, BATTERY_WIDTH, BATTERY_HEIGHT};
    int edge = 1;
    canvas_fill_rect(canvas, (Rect){body.x, body.y, body.width, edge}, outline);
    canvas_fill_rect(canvas, (Rect){body.x, body.y + body.height - edge, body.width, edge},
                     outline);
    canvas_fill_rect(canvas, (Rect){body.x, body.y, edge, body.height}, outline);
    canvas_fill_rect(canvas, (Rect){body.x + body.width - edge, body.y, edge, body.height},
                     outline);
    canvas_fill_rect(canvas,
                     (Rect){body.x + body.width, body.y + (body.height - BATTERY_NUB_HEIGHT) / 2,
                            BATTERY_NUB_WIDTH, BATTERY_NUB_HEIGHT},
                     outline);
    if (!status->battery_known) {
        return;
    }
    int percent = status->battery_percent < FULL_PERCENT ? status->battery_percent : FULL_PERCENT;
    Rect inner = {body.x + edge + BATTERY_INSET, body.y + edge + BATTERY_INSET,
                  body.width - 2 * (edge + BATTERY_INSET),
                  body.height - 2 * (edge + BATTERY_INSET)};
    Color fill = status->charging                 ? theme->colors->success
                 : percent <= LOW_BATTERY_PERCENT ? theme->colors->danger
                                                  : theme->colors->text;
    canvas_fill_rect(
        canvas, (Rect){inner.x, inner.y, inner.width * percent / FULL_PERCENT, inner.height}, fill);
}

static void draw_battery_block(Canvas *canvas, const Theme *theme, Rect bounds,
                               const AppDacStatus *status, const Font *small)
{
    char percent[NUMBER_CAPACITY];
    const char *text = NULL;
    if (status->battery_known) {
        StringBuilder builder = string_builder_make(percent, sizeof percent);
        string_builder_append_unsigned(&builder, status->battery_percent < FULL_PERCENT
                                                     ? status->battery_percent
                                                     : FULL_PERCENT);
        string_builder_append_char(&builder, '%');
        text = percent;
    }
    int text_width_px = text != NULL ? text_width(small, text) : 0;
    int gap = text != NULL ? 4 : 0;
    int total = BATTERY_WIDTH + BATTERY_NUB_WIDTH + gap + text_width_px;
    Rect battery = {bounds.x + bounds.width - total,
                    bounds.y + (bounds.height - BATTERY_HEIGHT) / 2, BATTERY_WIDTH, BATTERY_HEIGHT};
    draw_battery(canvas, theme, battery, status);
    if (text != NULL) {
        Rect area = {battery.x + BATTERY_WIDTH + BATTERY_NUB_WIDTH + gap, bounds.y, text_width_px,
                     bounds.height};
        label_draw(canvas, (TextStyle){.font = small, .color = theme->colors->text_secondary},
                   (Label){.area = area, .text = text});
    }
}

static const char *state_text(AppDacState state)
{
    switch (state) {
    case APP_DAC_PLAYING:
        return i18n_text(STR_BT_PLAYING);
    case APP_DAC_PAUSED:
        return i18n_text(STR_MENU_PAUSED);
    case APP_DAC_FAILED:
        return i18n_text(STR_USB_OUTPUT_FAILED);
    case APP_DAC_WAITING:
        break;
    }
    return i18n_text(STR_SETTINGS_USB_SOUND);
}

static Color state_color(const Theme *theme, AppDacState state)
{
    return state == APP_DAC_PLAYING  ? theme->colors->success
           : state == APP_DAC_FAILED ? theme->colors->danger
                                     : theme->colors->text_secondary;
}

static void draw_hero(Canvas *canvas, const Theme *theme, Rect card, const AppDacStatus *status,
                      const Font *title, const Font *small)
{
    int pad = CARD_PADDING;
    Rect inner = {card.x + pad, card.y + pad, card.width - 2 * pad, card.height - 2 * pad};
    int title_height = font_line_height(title);
    int small_height = font_line_height(small);
    int block = title_height + LINE_GAP + small_height;
    int top = inner.y + (inner.height - block) / 2;
    Rect title_row = {inner.x, top, inner.width, title_height};
    Rect status_row = {inner.x, top + title_height + LINE_GAP, inner.width, small_height};
    draw_battery_block(canvas, theme, title_row, status, small);

    char rate[RATE_CAPACITY];
    const char *main;
    if (status->bits == 0) {
        main = status->high_speed ? HIGH_SPEED_TEXT : FULL_SPEED_TEXT;
    } else {
        rate_text(status->sample_rate, rate, sizeof rate);
        main = rate;
    }
    int main_width = text_width(title, main);
    int reserved = BATTERY_WIDTH + BATTERY_NUB_WIDTH + 4 + text_width(small, "100%") + 8;
    int available = title_row.width - reserved;
    if (available < 0) {
        available = 0;
    }
    const Font *main_font = main_width <= available ? title : small;
    Rect main_area = {title_row.x, title_row.y, available, title_height};
    if (main_font == small) {
        main_area.y = title_row.y + (title_height - font_line_height(small)) / 2;
        main_area.height = font_line_height(small);
    }
    label_draw(canvas, (TextStyle){.font = main_font, .color = theme->colors->text},
               (Label){.area = main_area, .text = main});

    char line[TEXT_CAPACITY];
    StringBuilder builder = string_builder_make(line, sizeof line);
    if (status->bits != 0) {
        char bits[NUMBER_CAPACITY];
        bits_text(status->bits, bits, sizeof bits);
        string_builder_append(&builder, bits);
        string_builder_append(&builder, " \xC2\xB7 ");
    }
    string_builder_append(&builder, state_text(status->state));
    Color color = state_color(theme, status->state);
    int icon =
        status->state == APP_DAC_PLAYING || status->state == APP_DAC_PAUSED ? STATUS_ICON_SIZE : 0;
    if (icon > 0) {
        Rect icon_area = {status_row.x, status_row.y + (small_height - icon) / 2, icon, icon};
        ThemeIconId id =
            status->state == APP_DAC_PLAYING ? THEME_ICON_STATUS_PLAY : THEME_ICON_STATUS_PAUSE;
        icon_draw(canvas, theme, (Icon){.id = id, .area = icon_area, .color = color});
        status_row.x += icon + 4;
        status_row.width -= icon + 4;
    }
    label_draw(canvas, (TextStyle){.font = small, .color = color},
               (Label){.area = status_row, .text = line});
}

static void draw_volume(Canvas *canvas, const Theme *theme, Rect card, const AppDacStatus *status,
                        const Font *body, const Font *small)
{
    int pad = CARD_PADDING;
    Rect inner = {card.x + pad, card.y + pad, card.width - 2 * pad, card.height - 2 * pad};
    int body_height = font_line_height(body);
    int small_height = font_line_height(small);
    int row_height = body_height > small_height ? body_height : small_height;
    Rect title_row = {inner.x, inner.y, inner.width, row_height};
    label_draw(canvas, (TextStyle){.font = small, .color = theme->colors->text_secondary},
               (Label){.area = (Rect){title_row.x, title_row.y + (row_height - small_height) / 2,
                                      title_row.width, small_height},
                       .text = i18n_text(STR_MENU_VOLUME)});
    char volume[NUMBER_CAPACITY];
    char maximum[NUMBER_CAPACITY];
    StringBuilder builder = string_builder_make(volume, sizeof volume);
    string_builder_append_unsigned(&builder, status->volume);
    string_builder_append_char(&builder, '/');
    StringBuilder upper = string_builder_make(maximum, sizeof maximum);
    string_builder_append_unsigned(&upper, status->max_volume);
    string_builder_append(&builder, maximum);
    draw_right(canvas, body, theme->colors->text, title_row, volume);

    Rect bar = {inner.x, inner.y + inner.height - BAR_HEIGHT, inner.width, BAR_HEIGHT};
    box_draw(canvas, theme->colors, &theme->boxes->progress_track, bar);
    int filled = status->max_volume == 0 ? 0 : bar.width * status->volume / status->max_volume;
    if (filled > 0) {
        box_draw(canvas, theme->colors, &theme->boxes->progress_fill,
                 (Rect){bar.x, bar.y, filled, bar.height});
    }
}

void dac_screen_draw(Canvas *canvas, const Theme *theme, const AppDacStatus *status)
{
    int width = theme->metrics.screen_width;
    int height = theme->metrics.screen_height;
    backdrop_paint(canvas, theme, (Rect){0, 0, width, height});
    header_draw(canvas, theme, DAC_TITLE);
    const Font *body = font_or(theme->fonts.body, theme->fonts.small);
    const Font *small = font_or(theme->fonts.small, body);
    const Font *title = font_or(theme->fonts.title, body);
    if (body == NULL || small == NULL || title == NULL) {
        return;
    }
    if (width >= 280) {
        Rect title_row = theme_title_area(theme);
        int badge_width = text_width(small, status->high_speed ? HIGH_SPEED_TEXT : FULL_SPEED_TEXT);
        Rect badge = {width - theme->metrics.padding - badge_width, title_row.y, badge_width,
                      title_row.height};
        label_draw(
            canvas, (TextStyle){.font = small, .color = theme->colors->header_text},
            (Label){.area = badge, .text = status->high_speed ? HIGH_SPEED_TEXT : FULL_SPEED_TEXT});
    }
    Rect content = theme_content_area(theme);
    int pad = theme->metrics.padding;
    bool portrait = theme_is_portrait(theme);
    int card_width = content.width - 2 * pad;
    int hero_height = portrait ? 86 : 62;
    int volume_height = portrait ? 66 : 54;
    int total = hero_height + CARD_GAP + volume_height;
    int top = content.y + (content.height - total) / 2;
    Rect hero = {pad, top, card_width, hero_height};
    Rect volume = {pad, top + hero_height + CARD_GAP, card_width, volume_height};
    box_draw(canvas, theme->colors, &theme->boxes->section, hero);
    box_draw(canvas, theme->colors, &theme->boxes->section, volume);
    draw_hero(canvas, theme, hero, status, title, small);
    draw_volume(canvas, theme, volume, status, body, small);
}
