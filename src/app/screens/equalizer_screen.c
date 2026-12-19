#include "equalizer_screen.h"

#include <stddef.h>

#include "core/i18n.h"
#include "core/string_builder.h"
#include "core/utf8.h"
#include "hal/audio.h"
#include "hal/clock.h"
#include "ui/header.h"
#include "ui/label.h"
#include "ui/list_navigation.h"
#include "ui/navigation.h"

enum {
    INFO_TOP = 28,
    INFO_HEIGHT = 20,
    COLUMN_TOP = 52,
    COLUMN_HEIGHT = 82,
    ZERO_Y = 93,
    PIXELS_PER_DB = 3,
    COLUMN_LEFT = 6,
    TRACK_WIDTH = 2,
    BAR_WIDTH = 8,
    KNOB_WIDTH = 18,
    KNOB_HEIGHT = 4,
    LABEL_TOP = 136,
    HINT_TOP = 152,
    LINE_HEIGHT = 16,
    STACK_INFO_GAP = 4,
    STACK_ROWS_GAP = 6,
    STACK_ROW_HEIGHT = 20,
    STACK_ROW_INSET = 6,
    STACK_LABEL_WIDTH = 36,
    STACK_TRACK_HEIGHT = 2,
    STACK_BAR_HEIGHT = 8,
    STACK_KNOB_WIDTH = 4,
    STACK_KNOB_HEIGHT = 16,
    STACK_HINT_GAP = 8,
    EQ_CUT_CAPACITY = 16,
    SUMMARY_CHARACTERS = 7
};

typedef struct HintLines {
    StringId first;
    StringId second;
} HintLines;

static const HintLines PICK_LINES = {STR_SETTINGS_EQ_PICK_LINE_1, STR_SETTINGS_EQ_PICK_LINE_2};
static const HintLines EDIT_LINES = {STR_SETTINGS_EQ_EDIT_LINE_1, STR_SETTINGS_EQ_EDIT_LINE_2};
static const HintLines BYPASS_LINES = {STR_SETTINGS_EQ_BYPASS_LINE_1,
                                       STR_SETTINGS_EQ_BYPASS_LINE_2};

static const StringId PRESET_NAMES[EQUALIZER_PRESET_FILE] = {STR_OFF, STR_SETTINGS_EQ_CUSTOM,
                                                             STR_SETTINGS_EQ_PARAMETRIC};
static const char *const BAND_LABELS[EQUALIZER_CUSTOM_BANDS] = {"31", "63", "125", "250", "500",
                                                                "1k", "2k", "4k",  "8k",  "16k"};
static const char *const BAND_NAMES[EQUALIZER_CUSTOM_BANDS] = {
    "31 Hz", "63 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz"};
static const char CHECK_MARK[] = "\xE2\x9C\x93";

const char *equalizer_screen_preset_name(EqualizerPreset preset)
{
    return (unsigned)preset < EQUALIZER_PRESET_FILE ? i18n_text(PRESET_NAMES[preset]) : "";
}

static EqualizerChoice *choice_of(const EqualizerConfig *config)
{
    return &config->store->choice;
}

static bool above_equalizer_rate(void)
{
    return hal_audio_status().format.sample_rate > EQUALIZER_MAX_RATE;
}

static ScreenAction leave(const EqualizerConfig *config, ScreenAction action)
{
    bool leaving = action.type == SCREEN_ACTION_POP || action.type == SCREEN_ACTION_POP_TO_ROOT;
    if (leaving && !equalizer_store_save(config->store)) {
        toast_show(config->toast, i18n_text(STR_SETTINGS_EQ_SAVE_FAILED), hal_clock_milliseconds());
    }
    return action;
}

static void use_preset(const EqualizerConfig *config, EqualizerPreset preset)
{
    EqualizerChoice *choice = choice_of(config);
    if (preset == EQUALIZER_PRESET_FILE) {
        return;
    }
    if (choice->preset != preset) {
        choice->preset = preset;
        equalizer_store_apply(config->store);
    }
}

static bool preview_file(EqualizerScreen *equalizer, int index);
static bool same_name(const char *first, const char *second);

static bool file_is(const EqualizerScreen *equalizer, int file, const char *name)
{
    if (file < 0 || file >= equalizer->files.count) {
        return false;
    }
    char full[EQUALIZER_PRESET_NAME_CAPACITY];
    equalizer_files_name(&equalizer->files, file, full);
    return same_name(full, name);
}

static int preset_count(const void *context)
{
    const EqualizerScreen *equalizer = context;
    return EQUALIZER_PRESET_FILE + equalizer->files.count;
}

static const char *preset_label(const void *context, int index)
{
    const EqualizerScreen *equalizer = context;
    if (index < EQUALIZER_PRESET_FILE) {
        return i18n_text(PRESET_NAMES[index]);
    }
    int file = index - EQUALIZER_PRESET_FILE;
    return file < equalizer->files.count ? equalizer->files.names[file] : "";
}

static const char *preset_mark(const void *context, int index)
{
    const EqualizerScreen *equalizer = context;
    const EqualizerChoice *choice = choice_of(&equalizer->config);
    if (index < EQUALIZER_PRESET_FILE) {
        return (int)choice->preset == index ? CHECK_MARK : NULL;
    }
    int file = index - EQUALIZER_PRESET_FILE;
    return choice->preset == EQUALIZER_PRESET_FILE && file_is(equalizer, file, choice->preset_name)
               ? CHECK_MARK
               : NULL;
}

static bool preset_opens(const void *context, int index)
{
    (void)context;
    return index == EQUALIZER_PRESET_CUSTOM || index == EQUALIZER_PRESET_PARAMETRIC;
}

static ScreenAction choose_preset(void *context, int index)
{
    EqualizerScreen *equalizer = context;
    if (index == EQUALIZER_PRESET_CUSTOM || index == EQUALIZER_PRESET_PARAMETRIC) {
        use_preset(&equalizer->config, (EqualizerPreset)index);
        return screen_action_push(&equalizer->editor.screen);
    }
    if (index >= EQUALIZER_PRESET_FILE) {
        if (!preview_file(equalizer, index)) {
            return screen_action_none();
        }
        equalizer->file_preview = index;
    }
    return screen_action_pop();
}

static ScreenAction handle_picker_key(void *context, KeyEvent event, uint32_t now_ms)
{
    EqualizerScreen *equalizer = context;
    ListSelection selection = {.select = choose_preset, .hold = NULL, .context = equalizer};
    NavigationIntent intent = navigation_from_key(event).intent;
    ScreenAction action = list_navigation_handle(&equalizer->list, event, now_ms, selection);
    int selected = equalizer->list.selected;
    if (selected < EQUALIZER_PRESET_FILE) {
        use_preset(&equalizer->config, (EqualizerPreset)selected);
    } else if ((intent == NAVIGATION_NEXT || intent == NAVIGATION_PREVIOUS) &&
               selected != equalizer->file_preview) {
        equalizer->file_preview = selected;
        preview_file(equalizer, selected);
    }
    return leave(&equalizer->config, action);
}

static bool same_name(const char *first, const char *second)
{
    uint32_t index = 0;
    while (first[index] != '\0' && first[index] == second[index]) {
        index++;
    }
    return first[index] == second[index];
}

typedef struct ProblemText {
    uint8_t problem;
    uint8_t has_line;
    uint16_t text;
} ProblemText;

static const ProblemText PROBLEM_TEXTS[] = {
    {EQUALIZER_TEXT_TOO_LARGE, 0, STR_SETTINGS_EQ_FILE_TOO_BIG},
    {EQUALIZER_TEXT_EMPTY, 0, STR_SETTINGS_EQ_FILE_EMPTY},
    {EQUALIZER_TEXT_TOO_MANY_FILTERS, 0, STR_SETTINGS_EQ_TOO_MANY},
    {EQUALIZER_TEXT_GAIN, 1, STR_SETTINGS_EQ_GAIN_ERROR},
    {EQUALIZER_TEXT_Q, 1, STR_SETTINGS_EQ_Q_ERROR},
    {EQUALIZER_TEXT_FREQUENCY, 1, STR_SETTINGS_EQ_RANGE_ERROR},
    {EQUALIZER_TEXT_PREAMP, 1, STR_SETTINGS_EQ_RANGE_ERROR},
};

static void show_preset_error(EqualizerScreen *equalizer, EqualizerTextError error)
{
    StringId text = error.line > 0 ? STR_SETTINGS_EQ_PRESET_ERROR : STR_SETTINGS_EQ_PRESET_FAILED;
    for (size_t index = 0; index < sizeof PROBLEM_TEXTS / sizeof PROBLEM_TEXTS[0]; index++) {
        if (PROBLEM_TEXTS[index].problem == error.problem &&
            (PROBLEM_TEXTS[index].has_line == 0 || error.line > 0)) {
            text = (StringId)PROBLEM_TEXTS[index].text;
        }
    }
    char line[16];
    StringBuilder line_text = string_builder_make(line, sizeof line);
    string_builder_append_unsigned(&line_text, error.line);
    const char *arguments[] = {line};
    StringBuilder notice = string_builder_make(equalizer->notice, sizeof equalizer->notice);
    i18n_format(&notice, text, arguments, 1);
    toast_show(equalizer->config.toast, equalizer->notice, equalizer->now_ms);
}

static void show_skipped(EqualizerScreen *equalizer, uint32_t skipped)
{
    StringBuilder notice = string_builder_make(equalizer->notice, sizeof equalizer->notice);
    if (skipped == 1) {
        string_builder_append(&notice, i18n_text(STR_SETTINGS_EQ_SKIPPED_ONE));
    } else {
        char count[16];
        StringBuilder count_text = string_builder_make(count, sizeof count);
        string_builder_append_unsigned(&count_text, skipped);
        const char *arguments[] = {count};
        i18n_format(&notice, STR_SETTINGS_EQ_SKIPPED, arguments, 1);
    }
    toast_show(equalizer->config.toast, equalizer->notice, equalizer->now_ms);
}

static void enter_picker(void *context, uint32_t now_ms)
{
    EqualizerScreen *equalizer = context;
    equalizer->now_ms = now_ms;
    const EqualizerChoice *choice = choice_of(&equalizer->config);
    int selected = (int)choice->preset;
    if (choice->preset == EQUALIZER_PRESET_FILE) {
        selected = EQUALIZER_PRESET_FILE;
        for (int index = 0; index < equalizer->files.count; index++) {
            if (file_is(equalizer, index, choice->preset_name)) {
                selected = EQUALIZER_PRESET_FILE + index;
            }
        }
    }
    list_view_select(&equalizer->list, selected, now_ms);
    equalizer->file_preview = selected >= EQUALIZER_PRESET_FILE ? selected : -1;
    if (above_equalizer_rate()) {
        toast_show(equalizer->config.toast, i18n_text(STR_SETTINGS_EQ_BYPASS_HINT), now_ms);
    }
}

static void update_picker(void *context, uint32_t now_ms)
{
    EqualizerScreen *equalizer = context;
    equalizer->now_ms = now_ms;
}

static void draw_picker(void *context, Canvas *canvas)
{
    const EqualizerScreen *equalizer = context;
    const Theme *theme = equalizer->config.theme;
    header_draw(canvas, theme, equalizer->screen.title);
    list_view_draw(&equalizer->list, canvas, theme_content_area(theme), equalizer->now_ms);
}

static bool preview_file(EqualizerScreen *equalizer, int index)
{
    int file = index - EQUALIZER_PRESET_FILE;
    if (file < 0 || file >= equalizer->files.count) {
        return false;
    }
    char name[EQUALIZER_PRESET_NAME_CAPACITY];
    equalizer_files_name(&equalizer->files, file, name);
    EqualizerChoice *choice = choice_of(&equalizer->config);
    if (choice->preset == EQUALIZER_PRESET_FILE && same_name(choice->preset_name, name)) {
        return true;
    }
    EqualizerTextError error;
    if (!equalizer_store_select_file(equalizer->config.store, name, &error)) {
        show_preset_error(equalizer, error);
        return false;
    }
    if (error.skipped > 0) {
        show_skipped(equalizer, error.skipped);
    }
    return true;
}

static int8_t *gains_of(const EqualizerEditor *editor)
{
    return choice_of(&editor->config)->custom_gains;
}

static void append_decibels(StringBuilder *text, int value)
{
    if (value != 0) {
        string_builder_append_char(text, value > 0 ? '+' : '-');
    }
    string_builder_append_unsigned(text, (uint32_t)(value < 0 ? -value : value));
    string_builder_append(text, " dB");
}

static int largest_boost(const int8_t *gains)
{
    int boost = 0;
    for (int band = 0; band < EQUALIZER_CUSTOM_BANDS; band++) {
        boost = gains[band] > boost ? gains[band] : boost;
    }
    return boost;
}

enum {
    PARAM_FIELD_TYPE,
    PARAM_FIELD_FREQUENCY,
    PARAM_FIELD_Q,
    PARAM_FIELD_GAIN,
    PARAM_FIELD_COUNT = PARAM_FIELD_GAIN + 1,
    PARAM_FREQUENCY_COUNT = 31,
    PARAM_Q_COUNT = 14
};

static const uint16_t PARAM_FREQUENCIES[PARAM_FREQUENCY_COUNT] = {
    20,  25,   31,   40,   50,   63,   80,   100,  125,  160,  200,  250,   315,   400,   500,  630,
    800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000};
static const uint16_t PARAM_QS[PARAM_Q_COUNT] = {10,  14,  20,  30,  40,  50,  70,
                                                 100, 140, 200, 300, 500, 700, 1000};
static const StringId PARAM_FILTERS[3] = {STR_SETTINGS_EQ_PEAK, STR_SETTINGS_EQ_LOW_SHELF,
                                          STR_SETTINGS_EQ_HIGH_SHELF};
static const StringId PARAM_FIELDS[PARAM_FIELD_COUNT] = {
    STR_SETTINGS_EQ_TYPE, STR_SETTINGS_EQ_FREQUENCY, STR_SETTINGS_EQ_Q, STR_SETTINGS_EQ_GAIN};

static void append_tenths(StringBuilder *text, int tenths)
{
    if (tenths != 0) {
        string_builder_append_char(text, tenths > 0 ? '+' : '-');
    }
    int value = tenths < 0 ? -tenths : tenths;
    string_builder_append_unsigned(text, (uint32_t)(value / 10));
    if (value % 10 != 0) {
        string_builder_append_char(text, '.');
        string_builder_append_char(text, (char)('0' + value % 10));
    }
    string_builder_append(text, " dB");
}

static void append_frequency(StringBuilder *text, uint16_t frequency)
{
    string_builder_append_unsigned(text, frequency);
    string_builder_append(text, " Hz");
}

static void append_q(StringBuilder *text, uint16_t q)
{
    string_builder_append_unsigned(text, (uint32_t)(q / 100));
    string_builder_append_char(text, '.');
    string_builder_append_unsigned(text, (uint32_t)((q % 100) / 10));
}

static void describe_parametric(EqualizerEditor *editor)
{
    EqualizerChoice *choice = choice_of(&editor->config);
    StringBuilder band = string_builder_make(editor->band_text, sizeof editor->band_text);
    StringBuilder detail = string_builder_make(editor->preamp_text, sizeof editor->preamp_text);
    int count = choice->param_count;
    if (editor->band < count) {
        const EqualizerBand *filter = &choice->param_bands[editor->band];
        string_builder_append(&band, "F");
        string_builder_append_unsigned(&band, (uint32_t)(editor->band + 1));
        if (editor->editing) {
            string_builder_append(&band, "  ");
            string_builder_append(&band, i18n_text(PARAM_FIELDS[editor->field]));
            switch (editor->field) {
            case PARAM_FIELD_TYPE:
                string_builder_append(&detail, i18n_text(PARAM_FILTERS[filter->filter]));
                break;
            case PARAM_FIELD_FREQUENCY:
                append_frequency(&detail, filter->frequency_hz);
                break;
            case PARAM_FIELD_Q:
                string_builder_append(&detail, "Q ");
                append_q(&detail, filter->q_hundredths);
                break;
            default:
                append_tenths(&detail, filter->gain_tenths);
                break;
            }
        } else {
            string_builder_append(&band, "  ");
            string_builder_append(&band, i18n_text(PARAM_FILTERS[filter->filter]));
            append_frequency(&detail, filter->frequency_hz);
            string_builder_append(&detail, "  Q");
            append_q(&detail, filter->q_hundredths);
            string_builder_append(&detail, "  ");
            append_tenths(&detail, filter->gain_tenths);
        }
    } else if (editor->band == count) {
        string_builder_append(&band, i18n_text(STR_SETTINGS_EQ_PREAMP_NAME));
        append_tenths(&detail, choice->param_preamp_tenths);
    } else {
        const char *label = i18n_text(editor->band == count + 1 ? STR_SETTINGS_EQ_ADD_FILTER
                                                                : STR_SETTINGS_EQ_REMOVE_FILTER);
        string_builder_append(&band, label);
    }
}

static void describe(EqualizerEditor *editor)
{
    if (editor->parametric) {
        describe_parametric(editor);
        return;
    }
    const int8_t *gains = gains_of(editor);
    StringBuilder band = string_builder_make(editor->band_text, sizeof editor->band_text);
    string_builder_append(&band, BAND_NAMES[editor->band]);
    string_builder_append(&band, "   ");
    append_decibels(&band, gains[editor->band]);
    StringBuilder preamp = string_builder_make(editor->preamp_text, sizeof editor->preamp_text);
    int boost = largest_boost(gains);
    if (boost > 0) {
        char cut[EQ_CUT_CAPACITY];
        StringBuilder cut_text = string_builder_make(cut, sizeof cut);
        append_decibels(&cut_text, -boost);
        const char *arguments[] = {cut};
        i18n_format(&preamp, STR_SETTINGS_EQ_PREAMP, arguments, 1);
    }
}

static void change(EqualizerEditor *editor, int delta)
{
    int8_t *gain = &gains_of(editor)[editor->band];
    int next = *gain + delta;
    next = next < EQUALIZER_GAIN_MIN_DB   ? EQUALIZER_GAIN_MIN_DB
           : next > EQUALIZER_GAIN_MAX_DB ? EQUALIZER_GAIN_MAX_DB
                                          : next;
    if (next != *gain) {
        *gain = (int8_t)next;
        equalizer_store_apply(editor->config.store);
    }
    describe(editor);
}

static void move_band(EqualizerEditor *editor, int delta)
{
    int band = editor->band + delta;
    editor->band = band < 0                         ? 0
                   : band >= EQUALIZER_CUSTOM_BANDS ? EQUALIZER_CUSTOM_BANDS - 1
                                                    : band;
    describe(editor);
}

static void step(EqualizerEditor *editor, int delta)
{
    if (editor->editing) {
        change(editor, delta);
    } else {
        move_band(editor, delta);
    }
}

static int nearest_index(const uint16_t *values, int count, uint16_t value)
{
    int best = 0;
    uint32_t best_distance = UINT32_MAX;
    for (int index = 0; index < count; index++) {
        uint32_t distance = values[index] > value ? (uint32_t)(values[index] - value)
                                                  : (uint32_t)(value - values[index]);
        if (distance < best_distance) {
            best = index;
            best_distance = distance;
        }
    }
    return best;
}

static void parameter_default(EqualizerBand *filter)
{
    *filter = (EqualizerBand){
        .frequency_hz = 1000, .gain_tenths = 0, .q_hundredths = 100, .filter = EQUALIZER_PEAK};
}

static void parameter_adjust(EqualizerEditor *editor, int delta)
{
    EqualizerChoice *choice = choice_of(&editor->config);
    if (editor->band == choice->param_count) {
        int next = choice->param_preamp_tenths + delta * 10;
        next = next < EQUALIZER_PREAMP_MIN_TENTHS   ? EQUALIZER_PREAMP_MIN_TENTHS
               : next > EQUALIZER_PREAMP_MAX_TENTHS ? EQUALIZER_PREAMP_MAX_TENTHS
                                                    : next;
        choice->param_preamp_tenths = (int16_t)next;
        choice->param_preamp_set = true;
        equalizer_store_apply(editor->config.store);
    } else if (editor->band < choice->param_count) {
        EqualizerBand *filter = &choice->param_bands[editor->band];
        switch (editor->field) {
        case PARAM_FIELD_TYPE:
            filter->filter = (uint8_t)(((int)filter->filter + delta + 3) % 3);
            break;
        case PARAM_FIELD_FREQUENCY: {
            int index =
                nearest_index(PARAM_FREQUENCIES, PARAM_FREQUENCY_COUNT, filter->frequency_hz) +
                delta;
            index = index < 0                        ? 0
                    : index >= PARAM_FREQUENCY_COUNT ? PARAM_FREQUENCY_COUNT - 1
                                                     : index;
            filter->frequency_hz = PARAM_FREQUENCIES[index];
            break;
        }
        case PARAM_FIELD_Q: {
            int index = nearest_index(PARAM_QS, PARAM_Q_COUNT, filter->q_hundredths) + delta;
            index = index < 0 ? 0 : index >= PARAM_Q_COUNT ? PARAM_Q_COUNT - 1 : index;
            filter->q_hundredths = PARAM_QS[index];
            break;
        }
        default: {
            int next = filter->gain_tenths + delta * 10;
            next = next < EQUALIZER_GAIN_MIN_TENTHS   ? EQUALIZER_GAIN_MIN_TENTHS
                   : next > EQUALIZER_GAIN_MAX_TENTHS ? EQUALIZER_GAIN_MAX_TENTHS
                                                      : next;
            filter->gain_tenths = (int16_t)next;
            break;
        }
        }
        equalizer_store_apply(editor->config.store);
    }
    describe_parametric(editor);
}

static void parameter_move(EqualizerEditor *editor, int delta)
{
    EqualizerChoice *choice = choice_of(&editor->config);
    int maximum = choice->param_count + 2;
    int next = editor->band + delta;
    editor->band = next < 0 ? 0 : next > maximum ? maximum : next;
    describe_parametric(editor);
}

static void parameter_select(EqualizerEditor *editor)
{
    EqualizerChoice *choice = choice_of(&editor->config);
    int count = choice->param_count;
    if (editor->editing) {
        if (editor->band < count) {
            editor->field = (uint8_t)((editor->field + 1) % PARAM_FIELD_COUNT);
        } else {
            editor->editing = false;
        }
    } else if (editor->band < count || editor->band == count) {
        editor->editing = true;
        editor->field = 0;
    } else if (editor->band == count + 1) {
        if (count < EQUALIZER_PARAMETRIC_BANDS) {
            parameter_default(&choice->param_bands[count]);
            choice->param_count++;
            editor->band = count;
            equalizer_store_apply(editor->config.store);
        }
    } else if (count > 1) {
        choice->param_count--;
        editor->band = choice->param_count - 1;
        equalizer_store_apply(editor->config.store);
    }
    describe_parametric(editor);
}

static void parameter_reset(EqualizerEditor *editor)
{
    EqualizerChoice *choice = choice_of(&editor->config);
    if (editor->band < choice->param_count) {
        parameter_default(&choice->param_bands[editor->band]);
        equalizer_store_apply(editor->config.store);
    } else if (editor->band == choice->param_count) {
        choice->param_preamp_tenths = 0;
        choice->param_preamp_set = true;
        equalizer_store_apply(editor->config.store);
    }
    describe_parametric(editor);
}

static ScreenAction handle_parametric_key(EqualizerEditor *editor, KeyEvent event)
{
    NavigationIntent intent = navigation_from_key(event).intent;
    switch (intent) {
    case NAVIGATION_NEXT:
    case NAVIGATION_PREVIOUS:
        if (editor->editing) {
            parameter_adjust(editor, intent == NAVIGATION_NEXT ? 1 : -1);
        } else {
            parameter_move(editor, intent == NAVIGATION_NEXT ? 1 : -1);
        }
        return screen_action_none();
    case NAVIGATION_SELECT:
        parameter_select(editor);
        return screen_action_none();
    case NAVIGATION_OPTIONS:
        parameter_reset(editor);
        return screen_action_none();
    case NAVIGATION_BACK:
        if (editor->editing) {
            editor->editing = false;
            describe_parametric(editor);
            return screen_action_none();
        }
        return leave(&editor->config, screen_action_pop());
    case NAVIGATION_HOME:
    case NAVIGATION_NONE:
        return leave(&editor->config, navigation_exit_action(event));
    }
    return screen_action_none();
}

static ScreenAction handle_editor_key(void *context, KeyEvent event, uint32_t now_ms)
{
    (void)now_ms;
    EqualizerEditor *editor = context;
    if (editor->parametric) {
        return handle_parametric_key(editor, event);
    }
    NavigationIntent intent = navigation_from_key(event).intent;
    switch (intent) {
    case NAVIGATION_NEXT:
    case NAVIGATION_PREVIOUS:
        step(editor, intent == NAVIGATION_NEXT ? 1 : -1);
        return screen_action_none();
    case NAVIGATION_SELECT:
        editor->editing = !editor->editing;
        return screen_action_none();
    case NAVIGATION_OPTIONS:
        change(editor, -gains_of(editor)[editor->band]);
        return screen_action_none();
    case NAVIGATION_BACK:
        if (editor->editing) {
            editor->editing = false;
            return screen_action_none();
        }
        return leave(&editor->config, screen_action_pop());
    case NAVIGATION_HOME:
    case NAVIGATION_NONE:
        return leave(&editor->config, navigation_exit_action(event));
    }
    return screen_action_none();
}

static void enter_editor(void *context, uint32_t now_ms)
{
    (void)now_ms;
    EqualizerEditor *editor = context;
    editor->parametric = choice_of(&editor->config)->preset == EQUALIZER_PRESET_PARAMETRIC;
    if (editor->parametric) {
        editor->parametric = true;
        editor->band = 0;
        editor->field = 0;
    }
    editor->editing = false;
    editor->bypassed = above_equalizer_rate();
    describe(editor);
}

static void draw_text(Canvas *canvas, TextStyle style, Rect area, const char *text)
{
    label_draw(canvas, style, (Label){.area = area, .text = text});
}

static void draw_centered(Canvas *canvas, TextStyle style, Rect area, const char *text)
{
    draw_text(canvas, style, label_centered_area(style.font, area, text), text);
}

static void draw_info(const EqualizerEditor *editor, Canvas *canvas)
{
    const Theme *theme = editor->config.theme;
    int padding = theme->metrics.padding;
    int width = theme->metrics.screen_width - 2 * padding;
    TextStyle band = {.font = theme->fonts.title,
                      .color =
                          editor->editing ? theme->colors->selection_top : theme->colors->text};
    TextStyle preamp = {.font = theme->fonts.small, .color = theme->colors->text_secondary};
    draw_text(canvas, band, (Rect){padding, INFO_TOP, width, INFO_HEIGHT}, editor->band_text);
    int preamp_width = text_width(preamp.font, editor->preamp_text);
    draw_text(canvas, preamp,
              (Rect){padding + width - preamp_width, INFO_TOP, preamp_width, INFO_HEIGHT},
              editor->preamp_text);
}

static Rect bar_of(int center, int gain)
{
    int top = ZERO_Y - gain * PIXELS_PER_DB;
    int left = center - BAR_WIDTH / 2;
    return gain >= 0 ? (Rect){left, top, BAR_WIDTH, ZERO_Y - top}
                     : (Rect){left, ZERO_Y + 1, BAR_WIDTH, top - ZERO_Y};
}

static void draw_slider(const EqualizerEditor *editor, Canvas *canvas, int band)
{
    const Theme *theme = editor->config.theme;
    const ThemeColors *colors = theme->colors;
    bool selected = band == editor->band;
    int width = (theme->metrics.screen_width - 2 * COLUMN_LEFT) / EQUALIZER_CUSTOM_BANDS;
    int left = COLUMN_LEFT + band * width;
    int center = left + width / 2;
    int gain = gains_of(editor)[band];
    int knob_y = ZERO_Y - gain * PIXELS_PER_DB - KNOB_HEIGHT / 2;
    canvas_fill_rect(
        canvas, (Rect){center - TRACK_WIDTH / 2, COLUMN_TOP + 4, TRACK_WIDTH, COLUMN_HEIGHT - 8},
        colors->divider);
    bool grabbed = selected && editor->editing;
    canvas_fill_rect(canvas, bar_of(center, gain),
                     grabbed    ? colors->selection_shine
                     : selected ? colors->selection_background
                                : colors->text_tertiary);
    canvas_fill_rect(canvas, (Rect){center - KNOB_WIDTH / 2, knob_y, KNOB_WIDTH, KNOB_HEIGHT},
                     grabbed    ? colors->selection_text
                     : selected ? colors->text
                                : colors->text_secondary);
    TextStyle label = {.font = editor->config.theme->fonts.small,
                       .color = selected ? colors->text : colors->text_tertiary};
    draw_centered(canvas, label, (Rect){left, LABEL_TOP, width, LINE_HEIGHT}, BAND_LABELS[band]);
}

typedef struct StackGeometry {
    int info_top;
    int rows_top;
    int slider_left;
    int slider_width;
    int zero_x;
} StackGeometry;

static StackGeometry stack_geometry(const Theme *theme)
{
    int info_top = theme->metrics.header_height + STACK_INFO_GAP;
    int slider_left = STACK_ROW_INSET + STACK_LABEL_WIDTH;
    int slider_width = theme->metrics.screen_width - slider_left - 2 * STACK_ROW_INSET;
    return (StackGeometry){
        .info_top = info_top,
        .rows_top = info_top + INFO_HEIGHT + LINE_HEIGHT + STACK_ROWS_GAP,
        .slider_left = slider_left,
        .slider_width = slider_width,
        .zero_x = slider_left + slider_width / 2,
    };
}

static Rect side_bar_of(int zero_x, int middle, int gain)
{
    int end = zero_x + gain * PIXELS_PER_DB;
    int top = middle - STACK_BAR_HEIGHT / 2;
    return gain >= 0 ? (Rect){zero_x + 1, top, end - zero_x, STACK_BAR_HEIGHT}
                     : (Rect){end, top, zero_x - end, STACK_BAR_HEIGHT};
}

static void draw_stacked_slider(const EqualizerEditor *editor, Canvas *canvas,
                                StackGeometry geometry, int band)
{
    const ThemeColors *colors = editor->config.theme->colors;
    bool selected = band == editor->band;
    int top = geometry.rows_top + band * STACK_ROW_HEIGHT;
    int middle = top + STACK_ROW_HEIGHT / 2;
    int gain = gains_of(editor)[band];
    canvas_fill_rect(canvas,
                     (Rect){geometry.slider_left, middle - STACK_TRACK_HEIGHT / 2,
                            geometry.slider_width, STACK_TRACK_HEIGHT},
                     colors->divider);
    bool grabbed = selected && editor->editing;
    canvas_fill_rect(canvas, side_bar_of(geometry.zero_x, middle, gain),
                     grabbed    ? colors->selection_shine
                     : selected ? colors->selection_background
                                : colors->text_tertiary);
    int knob_x = geometry.zero_x + gain * PIXELS_PER_DB - STACK_KNOB_WIDTH / 2;
    canvas_fill_rect(
        canvas, (Rect){knob_x, middle - STACK_KNOB_HEIGHT / 2, STACK_KNOB_WIDTH, STACK_KNOB_HEIGHT},
        grabbed    ? colors->selection_text
        : selected ? colors->text
                   : colors->text_secondary);
    TextStyle label = {.font = editor->config.theme->fonts.small,
                       .color = grabbed    ? colors->selection_text
                                : selected ? colors->text
                                           : colors->text_tertiary};
    draw_text(
        canvas, label,
        (Rect){STACK_ROW_INSET + STACK_ROW_INSET / 2, top, STACK_LABEL_WIDTH, STACK_ROW_HEIGHT},
        BAND_LABELS[band]);
}

static HintLines hint_lines(const EqualizerEditor *editor)
{
    if (editor->bypassed) {
        return BYPASS_LINES;
    }
    return editor->editing ? EDIT_LINES : PICK_LINES;
}

static void draw_stacked_editor(const EqualizerEditor *editor, Canvas *canvas)
{
    const Theme *theme = editor->config.theme;
    int width = theme->metrics.screen_width;
    int padding = theme->metrics.padding;
    StackGeometry geometry = stack_geometry(theme);
    header_draw(canvas, theme, editor->screen.title);
    TextStyle band = {.font = theme->fonts.title,
                      .color =
                          editor->editing ? theme->colors->selection_top : theme->colors->text};
    TextStyle preamp = {.font = theme->fonts.small, .color = theme->colors->text_secondary};
    draw_text(canvas, band, (Rect){padding, geometry.info_top, width - 2 * padding, INFO_HEIGHT},
              editor->band_text);
    draw_text(canvas, preamp,
              (Rect){padding, geometry.info_top + INFO_HEIGHT, width - 2 * padding, LINE_HEIGHT},
              editor->preamp_text);
    canvas_fill_rect(canvas,
                     (Rect){STACK_ROW_INSET, geometry.rows_top + editor->band * STACK_ROW_HEIGHT,
                            width - 2 * STACK_ROW_INSET, STACK_ROW_HEIGHT},
                     editor->editing ? theme->colors->selection_background
                                     : theme->colors->header_top);
    int rows_height = EQUALIZER_CUSTOM_BANDS * STACK_ROW_HEIGHT;
    canvas_fill_rect(canvas, (Rect){geometry.zero_x, geometry.rows_top, 1, rows_height},
                     theme->colors->text_tertiary);
    for (int index = 0; index < EQUALIZER_CUSTOM_BANDS; index++) {
        draw_stacked_slider(editor, canvas, geometry, index);
    }
    TextStyle hint = {.font = theme->fonts.small, .color = theme->colors->text_tertiary};
    HintLines lines = hint_lines(editor);
    int hint_top = geometry.rows_top + rows_height + STACK_HINT_GAP;
    draw_centered(canvas, hint, (Rect){0, hint_top, width, LINE_HEIGHT}, i18n_text(lines.first));
    draw_centered(canvas, hint, (Rect){0, hint_top + LINE_HEIGHT, width, LINE_HEIGHT},
                  i18n_text(lines.second));
}

static void draw_parametric_editor(const EqualizerEditor *editor, Canvas *canvas)
{
    const Theme *theme = editor->config.theme;
    int width = theme->metrics.screen_width;
    int padding = theme->metrics.padding;
    header_draw(canvas, theme, i18n_text(STR_SETTINGS_EQ_PARAMETRIC_TITLE));
    TextStyle band = {.font = theme->fonts.title,
                      .color =
                          editor->editing ? theme->colors->selection_top : theme->colors->text};
    TextStyle detail = {.font = theme->fonts.small, .color = theme->colors->text_secondary};
    draw_text(canvas, band, (Rect){padding, INFO_TOP, width - 2 * padding, INFO_HEIGHT},
              editor->band_text);
    draw_text(canvas, detail,
              (Rect){padding, INFO_TOP + INFO_HEIGHT, width - 2 * padding, LINE_HEIGHT},
              editor->preamp_text);
    TextStyle hint = {.font = theme->fonts.small, .color = theme->colors->text_tertiary};
    draw_centered(
        canvas, hint, (Rect){0, HINT_TOP, width, LINE_HEIGHT},
        i18n_text(editor->editing ? STR_SETTINGS_EQ_PARAM_EDIT_HINT : STR_SETTINGS_EQ_PARAM_HINT));
}

static void draw_editor(void *context, Canvas *canvas)
{
    const EqualizerEditor *editor = context;
    const Theme *theme = editor->config.theme;
    if (editor->parametric) {
        draw_parametric_editor(editor, canvas);
        return;
    }
    if (theme_is_portrait(theme)) {
        draw_stacked_editor(editor, canvas);
        return;
    }
    int width = theme->metrics.screen_width;
    int column = (width - 2 * COLUMN_LEFT) / EQUALIZER_CUSTOM_BANDS;
    header_draw(canvas, theme, editor->screen.title);
    draw_info(editor, canvas);
    canvas_fill_rect(
        canvas, (Rect){COLUMN_LEFT + editor->band * column, COLUMN_TOP, column, COLUMN_HEIGHT},
        editor->editing ? theme->colors->selection_background : theme->colors->header_top);
    canvas_fill_rect(canvas, (Rect){COLUMN_LEFT, ZERO_Y, width - 2 * COLUMN_LEFT, 1},
                     theme->colors->text_tertiary);
    for (int band = 0; band < EQUALIZER_CUSTOM_BANDS; band++) {
        draw_slider(editor, canvas, band);
    }
    TextStyle hint = {.font = theme->fonts.small, .color = theme->colors->text_tertiary};
    draw_centered(canvas, hint, (Rect){0, HINT_TOP, width, LINE_HEIGHT},
                  i18n_text(editor->bypassed  ? STR_SETTINGS_EQ_BYPASS_HINT
                            : editor->editing ? STR_SETTINGS_EQ_EDIT_HINT
                                              : STR_SETTINGS_EQ_PICK_HINT));
}

static void init_editor(EqualizerEditor *editor, EqualizerConfig config)
{
    *editor = (EqualizerEditor){.config = config};
    editor->screen = (Screen){
        .title = i18n_text(STR_SETTINGS_EQ_CUSTOM_TITLE),
        .context = editor,
        .enter = enter_editor,
        .handle_key = handle_editor_key,
        .draw = draw_editor,
    };
}

Screen *equalizer_screen_init(EqualizerScreen *equalizer, EqualizerConfig config)
{
    *equalizer = (EqualizerScreen){.config = config};
    equalizer->model = (ListModel){.context = equalizer,
                                   .count = preset_count,
                                   .label = preset_label,
                                   .detail = preset_mark,
                                   .opens = preset_opens};
    list_view_init(&equalizer->list, &equalizer->model, config.theme, 0);
    equalizer->screen = (Screen){
        .title = i18n_text(STR_SETTINGS_EQUALIZER),
        .context = equalizer,
        .enter = enter_picker,
        .handle_key = handle_picker_key,
        .update = update_picker,
        .draw = draw_picker,
    };
    init_editor(&equalizer->editor, config);
    return &equalizer->screen;
}

ScreenAction equalizer_screen_open(void *context)
{
    EqualizerScreen *equalizer = context;
    equalizer_files_scan(&equalizer->files);
    return screen_action_push(&equalizer->screen);
}

const char *equalizer_screen_summary(const void *context)
{
    const EqualizerScreen *equalizer = context;
    const EqualizerChoice *choice = choice_of(&equalizer->config);
    if (choice->preset != EQUALIZER_PRESET_FILE) {
        return equalizer_screen_preset_name(choice->preset);
    }
    static char summary[SUMMARY_CHARACTERS + 1];
    size_t length = 0;
    size_t stem = equalizer_files_stem_length(choice->preset_name);
    while (length < SUMMARY_CHARACTERS && length < stem) {
        length++;
    }
    length = utf8_complete_length(choice->preset_name, length);
    for (size_t index = 0; index < length; index++) {
        summary[index] = choice->preset_name[index];
    }
    summary[length] = '\0';
    return summary;
}
