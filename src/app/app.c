#include "app/app.h"
#include "app/startup.h"

#include <stddef.h>

#include "app_internal.h"
#include "app_screens.h"
#include "core/deadline.h"
#include "core/draw_profile.h"
#include "core/i18n.h"
#include "core/key_lock.h"
#include "core/key_tracker.h"
#include "core/low_battery.h"
#include "core/power_policy.h"
#include "core/resident.h"
#include "core/string_builder.h"
#include "default_theme.h"
#include "engine/card_files.h"
#include "engine/clock_store.h"
#include "engine/cover_cache.h"
#include "engine/equalizer_store.h"
#include "engine/favorites_store.h"
#include "engine/library_rescan.h"
#include "engine/library_store.h"
#include "engine/listen_history.h"
#include "engine/music_check.h"
#include "engine/player.h"
#include "engine/settings_store.h"
#include "frame_overlay.h"
#include "gfx/frame_diff.h"
#include "gfx/strip_renderer.h"
#include "hal/audio.h"
#include "hal/clock.h"
#include "hal/display.h"
#include "hal/input.h"
#include "hal/language.h"
#include "hal/power.h"
#include "hal/system.h"
#include "screens/charge_screen.h"
#include "screens/dac_screen.h"
#include "settings/rocker.h"
#include "theme_store.h"
#include "ui/backdrop.h"
#include "ui/box.h"
#include "ui/choice_screen.h"
#include "ui/fade.h"
#include "ui/header.h"
#include "ui/icons.h"
#include "ui/label.h"
#include "ui/list_view.h"
#include "ui/marquee.h"
#include "ui/message_screen.h"
#include "ui/screen_stack.h"
#include "ui/slide.h"
#include "ui/status_bar.h"
#include "ui/toast.h"

enum {
    STRIP_HEIGHT = 34,
    NOTICE_STRIP_HEIGHT = 6,
    SEND_ROWS = STRIP_HEIGHT,
    RESCAN_PROGRESS_MS = 250,
    BATTERY_CHECK_MS = 250,
    CHARGE_LIT_MS = 5000,
    IDLE_RENDER_MS = 100,
    ACTIVITY_RENDER_MS = 700,
    NOW_PLAYING_ACTIVITY_MS = 1700,
    ANIMATION_FRAME_MS = 33,
    NOW_PLAYING_REFRESH_MS = 500,
    BATTERY_REFRESH_MS = 30000,
    NUMBER_CAPACITY = 12,
    PROGRESS_TEXT_CAPACITY = 64,
    MESSAGE_TEXT_CAPACITY = 64,
    START_REFUSAL_MS = 5000,
    AUTO_SAVER_ENTER_PERCENT = 15,
    AUTO_SAVER_EXIT_PERCENT = 25,
    SLEEP_FADE_MS = 5000
};

static const KeyConfig KEY_CONFIG = {
    .timing =
        {
            .long_press_ms = 600,
            .repeat_delay_ms = 400,
            .repeat_interval_ms = 120,
        },
    .behaviors =
        {
            [KEY_VOLUME_UP] = KEY_BEHAVIOR_REPEAT,
            [KEY_VOLUME_DOWN] = KEY_BEHAVIOR_REPEAT,
            [KEY_PLAY] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_MENU] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_BACK] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_POWER] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_WHEEL_UP] = KEY_BEHAVIOR_PRESS,
            [KEY_WHEEL_DOWN] = KEY_BEHAVIOR_PRESS,
        },
    .long_press_ms =
        {
            [KEY_VOLUME_UP] = 1000,
            [KEY_VOLUME_DOWN] = 1000,
            [KEY_POWER] = 2000,
        },
};

static const KeyConfig DAC_KEY_CONFIG = {
    .timing =
        {
            .long_press_ms = 600,
            .repeat_delay_ms = 400,
            .repeat_interval_ms = 120,
        },
    .behaviors =
        {
            [KEY_VOLUME_UP] = KEY_BEHAVIOR_TAP_HOLD_REPEAT,
            [KEY_VOLUME_DOWN] = KEY_BEHAVIOR_TAP_HOLD_REPEAT,
            [KEY_PLAY] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_MENU] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_BACK] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_POWER] = KEY_BEHAVIOR_TAP_OR_HOLD,
            [KEY_WHEEL_UP] = KEY_BEHAVIOR_PRESS,
            [KEY_WHEEL_DOWN] = KEY_BEHAVIOR_PRESS,
        },
    .long_press_ms =
        {
            [KEY_VOLUME_UP] = 1000,
            [KEY_VOLUME_DOWN] = 1000,
            [KEY_BACK] = 1000,
            [KEY_POWER] = 2000,
        },
};

typedef enum LayerKind {
    LAYER_NONE,
    LAYER_HOLDING,
    LAYER_SCREEN,
    LAYER_BRIGHTNESS,
    LAYER_PAGE,
    LAYER_MODES
} LayerKind;

typedef struct AppLayer {
    LayerKind kind;
    Key anchor;
    uint32_t anchor_at_ms;
    Screen *screen;
    const ScreenLayerHooks *hooks;
    ListView *list;
    int original_selected;
    int original_top;
    int page_rows;
    uint8_t brightness_original;
    uint8_t brightness_preview;
    bool changed;
    bool fallback_long;
    Key adjust_key;
    bool adjust_held;
    uint32_t adjust_pressed_ms;
    uint32_t next_repeat_ms;
    uint8_t mode_shuffle;
    uint8_t mode_repeat;
    uint8_t mode_last;
    bool touched;
} AppLayer;

typedef struct AppState {
    KeyTracker keys;
    KeyLock lock;
    AppLayer layer;
    bool rocker_swapped[KEY_COUNT];
    uint32_t dac_volume_until_ms;
    ThemeColors colors;
    Theme theme;
    Theme stage_theme;
    int shown_theme;
    FrameStats frame_stats;
    FrameStats update_stats;
    FrameStats draw_stats;
    FrameStats send_stats;
    uint32_t send_us;
    ScreenStack stack;
    LibraryStore library;
    Player player;
    SettingsStore settings;
    EqualizerStore equalizer;
    FavoritesStore favorites;
    SpokenStore spoken;
    ListenHistory history;
    ClockStore clock;
    CoverCache covers;
    PowerPolicy power;
    LowBattery low_battery;
    uint32_t battery_check_ms;
    bool usb_power;
    bool auto_battery_saver;
    PowerMode effective_power_mode;
    bool sleep_fading;
    uint32_t sleep_fade_start_ms;
    uint8_t sleep_fade_percent;
    bool rescan_requested;
    bool music_check_requested;
    bool light_after_frame;
    bool frame_changed;
    bool frame_stable;
    bool full_render;
    bool toast_was_visible;
    bool status_bar_valid;
    bool render_scheduled;
    bool seen_status_valid;
    PlayerStatus seen_status;
    uint32_t activity_until_ms;
    uint32_t clock_check_ms;
    bool key_activity;
    bool idle;
    uint32_t idle_render_ms;
    const char *goodbye_text;
    Toast toast;
    uint32_t shown_refusals;
    StatusBarState status_bar;
    AppScreens screens;
    MessageScreen notice;
    ChoiceScreen prompt;
    int prompt_default;
    int prompt_result;
    FrameDiff frame_diff;
    Fade splash;
    Fade goodbye;
    Slide slide;
    Screen *leaving;
    bool saying_goodbye;
    uint32_t now_ms;
    AppOptions options;
    bool display_on;
    bool powered_off;
    bool start_refused;
    bool charging;
    uint32_t charge_lit_until_ms;
    HalBattery charge_battery;
    AppDacStatus dac_status;
} AppState;

static AppState app;

static const FadeTiming SPLASH_TIMING = {.fade_ms = 300, .hold_ms = 200, .rising = true};
static const uint32_t SCREEN_ON_CLOCK_MHZ = 200;
static const uint32_t SCREEN_IDLE_CLOCK_MHZ = 24;
static const uint32_t BATTERY_SAVER_ACTIVE_CLOCK_MHZ = 96;
static const uint32_t IDLE_CLOCK_MHZ = 24;
static const FadeTiming GOODBYE_TIMING = {.fade_ms = 600, .hold_ms = 400, .rising = false};
static const char SPLASH_TEXT[] = "EchoPod";
static const char GOODBYE_TEXT[] = "Goodbye";
static const char START_CODE_MISSING[] = "Start-up code missing: reinstall the update";
static Color strip_pixels[HAL_DISPLAY_WIDTH * STRIP_HEIGHT];
static uint32_t row_hashes[HAL_DISPLAY_LONG_SIDE];

static Screen *top_screen(void)
{
    return screen_stack_top(&app.stack);
}

static const Theme *current_theme(void)
{
    return app.theme.metrics.screen_width > 0 ? &app.theme : &DEFAULT_THEME;
}

static Rect whole_screen(void)
{
    const ThemeMetrics *metrics = &current_theme()->metrics;
    return (Rect){0, 0, metrics->screen_width, metrics->screen_height};
}

static HalDisplayRotation rotation_for(Orientation orientation)
{
    switch (orientation) {
    case ORIENTATION_PORTRAIT:
        return HAL_DISPLAY_PORTRAIT;
    case ORIENTATION_PORTRAIT_FLIPPED:
        return HAL_DISPLAY_PORTRAIT_FLIPPED;
    case ORIENTATION_LANDSCAPE:
        return HAL_DISPLAY_LANDSCAPE;
    }
    return HAL_DISPLAY_LANDSCAPE;
}

static Orientation shown_orientation(const Settings *settings)
{
#ifdef ECHO_NEO
    if (settings->orientation == ORIENTATION_LANDSCAPE) {
        return ORIENTATION_PORTRAIT;
    }
#endif
    return settings->orientation;
}

static int theme_key(const Settings *settings)
{
    return (int)shown_orientation(settings) | settings->options[OPTION_ACCENT] << 2 |
           settings->options[OPTION_HIGHLIGHT] << 5 | settings->options[OPTION_STATUS_BAR] << 7 |
           settings->options[OPTION_THEME] << 8 | theme_store_revision() << 12;
}

static void wear_spacing(ThemeMetrics *metrics, const uint8_t *spacing)
{
    for (int id = 0; id < THEME_SPACING_COUNT; id++) {
        if (spacing[id] != THEME_PACKAGE_SPACING_UNSET) {
            theme_space(metrics, (ThemeSpacingId)id, spacing[id] - 1);
        }
    }
}

static void wear_fonts(ThemeFonts *fonts)
{
    const Font **fields[] = {&fonts->title, &fonts->body, &fonts->small, &fonts->status};
    const Font *const builtin[THEME_FONT_COUNT] = {
#define THEME_FONT(id, name, height) DEFAULT_THEME.fonts.name,
#include "ui/theme_fonts.def"
#undef THEME_FONT
    };
    for (size_t field = 0; field < sizeof fields / sizeof fields[0]; field++) {
        for (int id = 0; id < THEME_FONT_COUNT; id++) {
            const Font *worn = theme_store_font((ThemeFontId)id);
            if (*fields[field] == builtin[id] && worn != NULL) {
                *fields[field] = worn;
                break;
            }
        }
    }
}

static void wear_theme_file(Theme *theme, Theme *stage)
{
    const ThemePackage *package = theme_store_package();
    if (package != NULL) {
        wear_fonts(&theme->fonts);
        wear_fonts(&stage->fonts);
        theme->icons = theme_store_icons();
        theme->wallpaper = theme_store_wallpaper(theme_is_portrait(theme));
        theme->layout = &package->layouts[theme_is_portrait(theme) ? THEME_WALLPAPER_PORTRAIT
                                                                   : THEME_WALLPAPER_LANDSCAPE];
        wear_spacing(&theme->metrics, package->spacing);
    }
}

static void adopt_face_theme(void)
{
    uint8_t *options = app.settings.settings.options;
    uint8_t face = options[OPTION_NOW_PLAYING_FACE];
    if (face == NP_FACE_STANDARD) {
        return;
    }
    if (face < NP_FACE_COUNT) {
        options[OPTION_THEME] = (uint8_t)(THEME_CASSETTE + face - NP_FACE_CASSETTE);
    }
    options[OPTION_NOW_PLAYING_FACE] = NP_FACE_STANDARD;
    (void)settings_store_save(&app.settings);
}

static void apply_orientation(void)
{
    const Settings *settings = &app.settings.settings;
    Orientation orientation = shown_orientation(settings);
    theme_store_follow(settings->options[OPTION_THEME]);
    app.shown_theme = theme_key(settings);
    bool portrait = orientation != ORIENTATION_LANDSCAPE;
    ThemeChoice choice = {.accent = settings->options[OPTION_ACCENT],
                          .flat = settings->options[OPTION_HIGHLIGHT] != 0};
    const ThemePackage *package = theme_store_package();
    app.theme = default_theme_for(portrait);
    app.stage_theme = app.theme;
    default_theme_dress(&app.theme, package, choice, &app.colors);
    default_theme_stage(&app.stage_theme, package, choice, &app.colors);
    if (settings->options[OPTION_STATUS_BAR] == STATUS_BAR_LARGE) {
        default_theme_enlarge_status(&app.theme);
        default_theme_enlarge_status(&app.stage_theme);
    }
    wear_theme_file(&app.theme, &app.stage_theme);
    hal_display_set_rotation(rotation_for(orientation));
    frame_diff_init(&app.frame_diff, row_hashes, app.theme.metrics.screen_height);
}

static void follow_orientation(void)
{
    if (theme_key(&app.settings.settings) != app.shown_theme) {
        apply_orientation();
        app.frame_stable = false;
        app.full_render = true;
    }
    if (theme_store_tend_assets()) {
        app.frame_stable = false;
        app.full_render = true;
    }
    app.power.menu_is_media = app.settings.settings.options[OPTION_MENU_KEY] == MENU_KEY_NEXT;
}

static Key oriented_key(HalKeyTransition transition)
{
#ifdef ECHO_NEO
    return transition.key;
#else
    if (transition.pressed) {
        const Settings *settings = &app.settings.settings;
        app.rocker_swapped[transition.key] =
            rocker_swapped_in(settings->orientation) !=
            rocker_swaps_lists(settings->options[OPTION_VOLUME_KEYS]);
    }
    return rocker_key(transition.key, app.rocker_swapped[transition.key]);
#endif
}

static bool layer_transition(Key key, bool pressed, uint32_t time_ms);
static void layer_update(uint32_t now_ms);
static void layer_abort(uint32_t now_ms);
static void layer_draw_hud(Canvas *canvas, const Theme *theme);

static void read_input(void)
{
    HalKeyTransition transition;
    while (hal_input_next_transition(&transition)) {
        Key key = oriented_key(transition);
        KeyLockVerdict verdict =
            key_lock_transition(&app.lock, key, transition.pressed, transition.time_ms);
        switch (verdict) {
        case KEY_LOCK_PASS:
            if (!layer_transition(key, transition.pressed, transition.time_ms)) {
                if (transition.pressed) {
                    key_tracker_key_down(&app.keys, key, transition.time_ms);
                } else {
                    key_tracker_key_up(&app.keys, key, transition.time_ms);
                }
            }
            break;
        case KEY_LOCK_COMBO_STARTED:
            key_tracker_cancel(&app.keys, KEY_PLAY);
            key_tracker_cancel(&app.keys, KEY_POWER);
            layer_abort(transition.time_ms);
            break;
        case KEY_LOCK_REFUSED:
            toast_show(&app.toast, i18n_text(STR_LOCKED_HINT), transition.time_ms);
            break;
        case KEY_LOCK_SWALLOW:
            break;
        }
    }
}

static void use_screen_key_behaviors(void);

static bool slide_running(void);
static bool fade_running(void);
static void use_wanted_clock(void);

static bool playback_changed(const PlayerStatus *first, const PlayerStatus *second)
{
    return first->state != second->state || first->has_track != second->has_track ||
           first->track != second->track || first->duration_ms != second->duration_ms ||
           first->volume != second->volume || first->shuffle != second->shuffle ||
           first->repeat != second->repeat || first->place.number != second->place.number ||
           first->place.total != second->place.total || first->spoken != second->spoken ||
           first->chapters != second->chapters || first->chapter != second->chapter ||
           first->ab_repeat != second->ab_repeat || first->format.codec != second->format.codec ||
           first->format.sample_rate != second->format.sample_rate ||
           first->format.bits_per_sample != second->format.bits_per_sample;
}

static void sync_effective_power_mode(void)
{
    PowerMode wanted =
        app.auto_battery_saver ? POWER_MODE_BATTERY_SAVER : app.settings.settings.power_mode;
    if (app.effective_power_mode != wanted) {
        app.effective_power_mode = wanted;
        app.frame_stable = false;
        app.full_render = true;
        use_wanted_clock();
    }
}

static void use_wanted_clock(void)
{
    if (app.stack.depth > 0 && top_screen() == &app.screens.diagnostics.screen) {
        return;
    }
    PowerMode mode = app.effective_power_mode;
    uint32_t now_ms = hal_clock_milliseconds();
    bool active =
        app.display_on && (app.key_activity || (int32_t)(app.activity_until_ms - now_ms) > 0 ||
                           slide_running() || fade_running());
    hal_audio_allow_slow_clock(mode != POWER_MODE_MAX_PERFORMANCE);
    if (!hal_audio_status().idle) {
        return;
    }
    uint32_t wanted;
    if (!app.display_on) {
        wanted = IDLE_CLOCK_MHZ;
    } else if (mode == POWER_MODE_MAX_PERFORMANCE) {
        wanted = SCREEN_ON_CLOCK_MHZ;
    } else if (mode == POWER_MODE_BATTERY_SAVER && active) {
        wanted = BATTERY_SAVER_ACTIVE_CLOCK_MHZ;
    } else {
        wanted = active ? SCREEN_ON_CLOCK_MHZ : SCREEN_IDLE_CLOCK_MHZ;
    }
    if (hal_system_clock_mhz() != wanted) {
        hal_system_set_clock_mhz(wanted);
    }
}

static void light_after_first_frame(void)
{
    if (app.light_after_frame) {
        app.light_after_frame = false;
        hal_display_set_power(true);
    }
}

static void set_display(bool on)
{
    app.display_on = on;
    app.light_after_frame = on;
    if (on) {
        app.activity_until_ms = hal_clock_milliseconds() + ACTIVITY_RENDER_MS;
    }
    app.frame_stable = false;
    app.full_render = true;
    if (on) {
        frame_diff_forget(&app.frame_diff);
    } else {
        hal_display_set_power(false);
    }
    use_wanted_clock();
    if (screen_stack_depth(&app.stack) > 0) {
        use_screen_key_behaviors();
    }
}

static void update_button_lock(uint32_t now_ms)
{
    if (!key_lock_update(&app.lock, now_ms)) {
        return;
    }
    toast_show(&app.toast, i18n_text(app.lock.locked ? STR_BUTTONS_LOCKED : STR_BUTTONS_UNLOCKED),
               now_ms);
    if (!app.display_on) {
        power_policy_wake(&app.power, now_ms);
        set_display(true);
    }
}
static void save_settings(void)
{
    settings_store_capture(&app.settings, player_status(&app.player));
    settings_store_save(&app.settings);
    equalizer_store_save(&app.equalizer);
}

static bool history_on(void)
{
    return app.settings.settings.options[OPTION_LISTEN_HISTORY] == LISTEN_HISTORY_ON;
}

static void follow_history(const PlayerStatus *status, uint32_t now_ms)
{
    if (history_on()) {
        listen_history_follow(&app.history, &app.library.library, status, now_ms);
    } else {
        listen_history_close(&app.history, now_ms);
    }
}

static void save_session(void)
{
    listen_history_close(&app.history, hal_clock_milliseconds());
    spoken_store_flush(&app.spoken, player_status(&app.player), hal_clock_milliseconds());
    player_save(&app.player);
    save_settings();
}

static void power_off_now(void)
{
    set_display(false);
    app.powered_off = true;
    hal_power_off();
}

static void light_charge_screen(uint32_t now_ms)
{
    app.charge_lit_until_ms = now_ms + CHARGE_LIT_MS;
    if (!app.display_on) {
        set_display(true);
    }
}

static void start_charging(uint32_t now_ms)
{
    app.auto_battery_saver = false;
    app.sleep_fading = false;
    app.sleep_fade_percent = 100;
    sync_effective_power_mode();
    if (player_status(&app.player).state == PLAYER_PLAYING) {
        player_toggle_pause(&app.player);
    }
    player_release_output(&app.player);
    hal_audio_set_fade(100);
    app.charging = true;
    app.charge_battery = hal_power_battery();
    app.frame_stable = false;
    app.full_render = true;
    light_charge_screen(now_ms);
}

static void stop_charging(uint32_t now_ms)
{
    app.charging = false;
    power_policy_wake(&app.power, now_ms);
    if (!app.display_on) {
        set_display(true);
    }
    app_show_splash();
}

static void finish_shut_down(void)
{
    app.saying_goodbye = false;
    if (hal_power_battery().usb_power) {
        start_charging(app.now_ms);
        return;
    }
    power_off_now();
}

static void shut_down(const char *text, bool shown)
{
    app.goodbye_text = text;
    save_session();
    if (shown && !app.display_on) {
        power_policy_wake(&app.power, app.now_ms);
        set_display(true);
    }
    if (!app.display_on || !settings_animations_on(app.settings.settings.options)) {
        finish_shut_down();
        return;
    }
    fade_start(&app.goodbye, app.now_ms, GOODBYE_TIMING);
    app.saying_goodbye = true;
}

static bool fade_running(void)
{
    return app.saying_goodbye || !fade_finished(&app.splash, app.now_ms);
}

static void drain_key_events(void)
{
    KeyEvent event;
    while (key_tracker_next_event(&app.keys, &event)) {
    }
}

static void use_screen_key_behaviors(void)
{
    bool hold = !app.display_on || top_screen()->hold_volume_keys;
    KeyBehavior volume = hold ? KEY_BEHAVIOR_TAP_HOLD_REPEAT : KEY_BEHAVIOR_REPEAT;
    key_tracker_set_behavior(&app.keys, KEY_VOLUME_UP, volume);
    key_tracker_set_behavior(&app.keys, KEY_VOLUME_DOWN, volume);
#ifdef ECHO_NEO
    bool at_once = false;
#else
    bool at_once = app.display_on && top_screen()->select_on_press;
#endif
    key_tracker_set_behavior(&app.keys, KEY_PLAY,
                             at_once ? KEY_BEHAVIOR_PRESS : KEY_BEHAVIOR_TAP_OR_HOLD);
}

static bool opens_now_playing(KeyEvent event)
{
    return event.key == KEY_MENU && event.gesture == KEY_GESTURE_PRESS &&
           player_status(&app.player).has_track && top_screen() != &app.screens.now_playing.screen;
}

static bool settings_open(void)
{
    for (int index = 0; index < app.stack.depth; index++) {
        if (app.stack.screens[index] == &app.screens.settings.menu.screen) {
            return true;
        }
    }
    return false;
}

static bool opens_settings(KeyEvent event)
{
    return event.key == KEY_MENU && event.gesture == KEY_GESTURE_LONG_PRESS &&
           top_screen() != &app.screens.now_playing.screen && !settings_open();
}

static ScreenAction now_playing_action(void)
{
    return top_screen() == &app.screens.up_next.screen
               ? screen_action_pop()
               : screen_action_push(&app.screens.now_playing.screen);
}

static void start_slide(Screen *leaving, int depth_before, uint32_t now_ms)
{
    if (top_screen() == leaving) {
        return;
    }
    uint32_t duration =
        app.effective_power_mode == POWER_MODE_BATTERY_SAVER
            ? 0
            : settings_animation_ms(app.settings.settings.options, SLIDE_DURATION_MS);
    app.leaving = leaving;
    app.frame_stable = false;
    app.full_render = true;
    if (duration == 0) {
        app.slide.active = false;
        return;
    }
    bool deeper = screen_stack_depth(&app.stack) > depth_before;
    slide_start(&app.slide, now_ms, deeper ? SLIDE_FORWARD : SLIDE_BACK, duration);
}

static bool slide_running(void)
{
    return app.slide.active && !slide_finished(&app.slide, app.now_ms);
}

static void dispatch_to_screen(KeyEvent event, uint32_t now_ms)
{
    Screen *screen = top_screen();
    int depth_before = screen_stack_depth(&app.stack);
    ScreenAction action = opens_now_playing(event) ? now_playing_action()
                          : opens_settings(event)
                              ? screen_action_push(&app.screens.settings.menu.screen)
                              : screen->handle_key(screen->context, event, now_ms);
    if (screen_stack_apply(&app.stack, action, now_ms)) {
        use_screen_key_behaviors();
        start_slide(screen, depth_before, hal_clock_milliseconds());
    }
}

static bool may_show_now_playing(void)
{
    PlayerStatus status = player_status(&app.player);
    Screen *top = top_screen();
    return status.has_track && status.state == PLAYER_PLAYING &&
           top != &app.screens.now_playing.screen && !top->stays_on_wake;
}

static void show_now_playing(uint32_t now_ms)
{
    if (may_show_now_playing() &&
        screen_stack_apply(&app.stack, screen_action_push(&app.screens.now_playing.screen),
                           now_ms)) {
        use_screen_key_behaviors();
    }
}

static void run_background(KeyEvent event)
{
    NowPlayingControls controls = now_playing_controls_of(app.settings.settings.options);
    NowPlayingCommand command = now_playing_command_with(event, controls);
    switch (command) {
    case NOW_PLAYING_TOGGLE_PAUSE:
        player_toggle_pause(&app.player);
        break;
    case NOW_PLAYING_NEXT:
        player_skip(&app.player, 1);
        break;
    case NOW_PLAYING_PREVIOUS:
        player_skip(&app.player, -1);
        break;
    case NOW_PLAYING_VOLUME_UP:
        player_change_volume(&app.player, 1);
        break;
    case NOW_PLAYING_VOLUME_DOWN:
        player_change_volume(&app.player, -1);
        break;
    case NOW_PLAYING_SEEK_FORWARD:
    case NOW_PLAYING_SEEK_BACK:
        player_jump(&app.player, command == NOW_PLAYING_SEEK_FORWARD ? NOW_PLAYING_SCRUB_STEP_MS
                                                                     : -NOW_PLAYING_SCRUB_STEP_MS);
        break;
    default:
        break;
    }
}

static bool ignored_power_tap(KeyEvent event)
{
    return app.options.ignore_power_taps && event.key == KEY_POWER &&
           event.gesture == KEY_GESTURE_PRESS;
}

#ifdef ECHO_NEO
static bool neo_volume_key(KeyEvent *event)
{
    if (event->key == KEY_PLAY && event->gesture == KEY_GESTURE_LONG_PRESS) {
        *event = (KeyEvent){.key = KEY_BACK, .gesture = KEY_GESTURE_PRESS};
        return false;
    }
    bool volume = event->key == KEY_VOLUME_UP || event->key == KEY_VOLUME_DOWN;
    if (!volume || !app.display_on || top_screen()->hold_volume_keys) {
        return false;
    }
    player_change_volume(&app.player, event->key == KEY_VOLUME_UP ? 1 : -1);
    return true;
}
#endif

static bool playback_button(KeyEvent event, PlaybackButton *button)
{
    if (event.key > KEY_MENU) {
        return false;
    }
    bool held = event.gesture == KEY_GESTURE_LONG_PRESS || event.gesture == KEY_GESTURE_REPEAT;
    if (!held && event.gesture != KEY_GESTURE_PRESS) {
        return false;
    }
    *button = (PlaybackButton)((int)event.key * 2 + (held ? 1 : 0));
    return true;
}
static void mapped_navigation(ButtonAction action, uint32_t now_ms)
{
    app_wake();
    if (!app.display_on) {
        set_display(true);
    }
    if (action == BUTTON_ACTION_UP_NEXT && !player_status(&app.player).has_track) {
        return;
    }
    Screen *screen = top_screen();
    int depth_before = screen_stack_depth(&app.stack);
    ScreenAction target = action == BUTTON_ACTION_HOME ? screen_action_pop_to_root()
                          : screen == &app.screens.up_next.screen
                              ? screen_action_pop()
                              : screen_action_push(&app.screens.up_next.screen);
    if (screen_stack_apply(&app.stack, target, now_ms)) {
        use_screen_key_behaviors();
        start_slide(screen, depth_before, hal_clock_milliseconds());
    }
}
static void mapped_action(ButtonAction action, uint32_t now_ms)
{
    switch (action) {
    case BUTTON_ACTION_PLAY_PAUSE:
        player_toggle_pause(&app.player);
        break;
    case BUTTON_ACTION_AB_REPEAT: {
        PlayerMark mark = player_repeat_mark(&app.player);
        StringId text = mark == PLAYER_MARK_REFUSED    ? STR_AB_AFTER_A
                        : mark == PLAYER_MARK_NO_TRACK ? STR_MENU_NOTHING_IS_PLAYING
                        : mark == PLAYER_MARK_A        ? STR_AB_A
                        : mark == PLAYER_MARK_B        ? STR_BUTTONS_ACTION_AB_REPEAT
                                                       : STR_AB_OFF;
        toast_show(&app.toast, i18n_text(text), now_ms);
        break;
    }
    case BUTTON_ACTION_NEXT:
        player_skip(&app.player, 1);
        break;
    case BUTTON_ACTION_PREVIOUS:
        player_skip(&app.player, -1);
        break;
    case BUTTON_ACTION_VOLUME_UP:
        player_change_volume(&app.player, 1);
        break;
    case BUTTON_ACTION_VOLUME_DOWN:
        player_change_volume(&app.player, -1);
        break;
    case BUTTON_ACTION_UP_NEXT:
    case BUTTON_ACTION_HOME:
        mapped_navigation(action, now_ms);
        break;
    case BUTTON_ACTION_SEEK_FORWARD:
        player_jump(&app.player, NOW_PLAYING_SCRUB_STEP_MS);
        break;
    case BUTTON_ACTION_SEEK_BACK:
        player_jump(&app.player, -NOW_PLAYING_SCRUB_STEP_MS);
        break;
    case BUTTON_ACTION_GAIN_TOGGLE: {
        app.settings.settings.gain = app.settings.settings.gain == GAIN_LOW ? GAIN_HIGH : GAIN_LOW;
        settings_store_apply_hardware(&app.settings.settings);
        settings_store_save(&app.settings);
        StringId text =
            app.settings.settings.gain == GAIN_HIGH ? STR_SETTINGS_HIGH : STR_SETTINGS_LOW;
        toast_show(&app.toast, i18n_text(text), now_ms);
        break;
    }
    case BUTTON_ACTION_FAVORITE_ALBUM: {
        PlayerStatus status = player_status(&app.player);
        LibraryTrack track;
        if (!status.has_track || !library_read_track(&app.library.library, status.track, &track)) {
            toast_show(&app.toast, i18n_text(STR_MENU_NOTHING_IS_PLAYING), now_ms);
            break;
        }
        FavoriteResult result = favorites_store_toggle_album(&app.favorites, track.album);
        toast_show(&app.toast, favorites_store_message(result), now_ms);
        break;
    }
    default:
        break;
    }
}
static bool mapped_playback(KeyEvent event, uint32_t now_ms)
{
    PlaybackButton button;
    if (app.display_on && top_screen() != &app.screens.now_playing.screen) {
        return false;
    }
    if (!playback_button(event, &button)) {
        return false;
    }
    ButtonAction action = settings_button_action(&app.settings.settings, button);
    if (action == BUTTON_ACTION_DEFAULT) {
        return false;
    }
    if (event.gesture == KEY_GESTURE_REPEAT && action != BUTTON_ACTION_VOLUME_UP &&
        action != BUTTON_ACTION_VOLUME_DOWN && action != BUTTON_ACTION_SEEK_FORWARD &&
        action != BUTTON_ACTION_SEEK_BACK) {
        return true;
    }
    mapped_action(action, now_ms);
    return true;
}
static const ScreenLayerHooks *screen_layer_hooks(const Screen *screen, Key anchor)
{
    if (screen == NULL || screen->layers == NULL) {
        return NULL;
    }
    for (uint8_t index = 0; index < screen->layers->count; index++) {
        const ScreenLayerBinding *binding = &screen->layers->bindings[index];
        if (binding->anchor == anchor) {
            return binding->hooks;
        }
    }
    return NULL;
}

static uint32_t layer_long_ms(Key key)
{
    uint32_t own = app.keys.config.long_press_ms[key];
    return own != 0 ? own : app.keys.config.timing.long_press_ms;
}

static int layer_count(ListView *list)
{
    return list != NULL && list->model != NULL && list->model->count != NULL
               ? list->model->count(list->model->context)
               : 0;
}

static ListView *layer_page_list(const Screen *screen)
{
    ListView *list = screen != NULL ? screen->layer_list : NULL;
    return list != NULL && layer_count(list) > list_view_rows(list) ? list : NULL;
}

static bool layer_anchor_available(Key key)
{
    Screen *screen = top_screen();
    if (!app.display_on || app.charging || screen == NULL) {
        return false;
    }
    if (key == KEY_PLAY) {
        if (screen != &app.screens.now_playing.screen ||
            settings_button_action(&app.settings.settings, PLAYBACK_PLAY_HOLD) !=
                BUTTON_ACTION_DEFAULT) {
            return false;
        }
        return screen_layer_hooks(screen, KEY_PLAY) != NULL;
    }
    if (key == KEY_MENU) {
        if (screen == &app.screens.now_playing.screen &&
            settings_button_action(&app.settings.settings, PLAYBACK_MENU_HOLD) !=
                BUTTON_ACTION_DEFAULT) {
            return false;
        }
        return true;
    }
    if (key == KEY_BACK) {
        if (screen == &app.screens.now_playing.screen) {
            return player_status(&app.player).has_track;
        }
        return layer_page_list(screen) != NULL;
    }
    return false;
}

static void layer_adjust_key(Key key, bool fast, uint32_t now_ms)
{
    AppLayer *layer = &app.layer;
    if (layer->kind != LAYER_PAGE) {
        key =
            rocker_key(key, rocker_turns_volume(app.settings.settings.options[OPTION_VOLUME_KEYS]));
    }
    int direction = (key == KEY_VOLUME_UP || key == KEY_WHEEL_DOWN) ? 1 : -1;
    if (layer->kind == LAYER_SCREEN) {
        if (layer->hooks != NULL && layer->hooks->adjust != NULL) {
            layer->hooks->adjust(layer->screen, direction, fast, now_ms);
            layer->changed = true;
        }
    } else if (layer->kind == LAYER_BRIGHTNESS) {
        int next = (int)layer->brightness_preview + direction;
        if (next < SETTINGS_BRIGHTNESS_MIN) {
            next = SETTINGS_BRIGHTNESS_MIN;
        }
        if (next > SETTINGS_BRIGHTNESS_MAX) {
            next = SETTINGS_BRIGHTNESS_MAX;
        }
        if ((uint8_t)next != layer->brightness_preview) {
            layer->brightness_preview = (uint8_t)next;
            layer->changed = true;
            hal_display_set_brightness(layer->brightness_preview);
        }
    } else if (layer->kind == LAYER_PAGE && layer->list != NULL) {
        ListView *list = layer->list;
        int count = layer_count(list);
        if (count > 0) {
            int target = list->selected + direction * layer->page_rows;
            if (target < 0) {
                target = 0;
            }
            if (target >= count) {
                target = count - 1;
            }
            if (target != list->selected) {
                list_view_select(list, target, now_ms);
                layer->changed = true;
            }
        }
    } else if (layer->kind == LAYER_MODES) {
        if (direction > 0) {
            layer->mode_repeat = layer->mode_repeat == REPEAT_OFF   ? REPEAT_ALL
                                 : layer->mode_repeat == REPEAT_ALL ? REPEAT_ONE
                                                                    : REPEAT_OFF;
            layer->mode_last = 0;
        } else {
            layer->mode_shuffle = layer->mode_shuffle == SHUFFLE_OFF     ? SHUFFLE_SONGS
                                  : layer->mode_shuffle == SHUFFLE_SONGS ? SHUFFLE_ALBUMS
                                                                         : SHUFFLE_OFF;
            layer->mode_last = 1;
        }
        layer->changed = true;
    }
    app.full_render = true;
    app.frame_stable = false;
    app.key_activity = true;
}

static void layer_finish(bool commit, uint32_t now_ms)
{
    AppLayer *layer = &app.layer;
    if (layer->kind < LAYER_SCREEN) {
        return;
    }
    if (layer->kind == LAYER_SCREEN) {
        if (layer->hooks != NULL && layer->hooks->finish != NULL) {
            layer->hooks->finish(layer->screen, commit, now_ms);
        }
    } else if (layer->kind == LAYER_BRIGHTNESS) {
        if (commit && layer->changed && layer->brightness_preview != layer->brightness_original) {
            Settings next = app.settings.settings;
            next.brightness = layer->brightness_preview;
            if (!settings_store_save_candidate(&app.settings, &next)) {
                hal_display_set_brightness(layer->brightness_original);
                toast_show(&app.toast, i18n_text(STR_SETTINGS_SAVE_FAILED), now_ms);
            }
        } else {
            hal_display_set_brightness(layer->brightness_original);
        }
    } else if (layer->kind == LAYER_PAGE && layer->list != NULL && !commit) {
        layer->list->selected = layer->original_selected;
        layer->list->top = layer->original_top;
        layer->list->selection_changed_ms = now_ms;
    } else if (layer->kind == LAYER_MODES && commit && layer->changed) {
        PlayerStatus status = player_status(&app.player);
        Settings next = app.settings.settings;
        next.volume = status.volume;
        next.shuffle = (ShuffleMode)layer->mode_shuffle;
        next.repeat = (RepeatMode)layer->mode_repeat;
        if (!settings_store_save_candidate(&app.settings, &next)) {
            toast_show(&app.toast, i18n_text(STR_SETTINGS_SAVE_FAILED), now_ms);
        } else {
            if (layer->mode_shuffle != (uint8_t)status.shuffle) {
                player_set_shuffle(&app.player, (ShuffleMode)layer->mode_shuffle,
                                   hal_clock_microseconds());
            }
            if (layer->mode_repeat != (uint8_t)status.repeat) {
                player_set_repeat(&app.player, (RepeatMode)layer->mode_repeat);
            }
        }
    }
    bool fallback = layer->fallback_long && !layer->touched && commit;
    Key anchor = layer->anchor;
    *layer = (AppLayer){0};
    app.full_render = true;
    app.frame_stable = false;
    app.key_activity = true;
    if (fallback) {
        KeyEvent event = {.key = anchor, .gesture = KEY_GESTURE_LONG_PRESS};
        if (!mapped_playback(event, now_ms)) {
            dispatch_to_screen(event, now_ms);
        }
    }
}

static void layer_abort(uint32_t now_ms)
{
    if (app.layer.kind >= LAYER_SCREEN) {
        layer_finish(false, now_ms);
    } else {
        app.layer.kind = LAYER_NONE;
    }
}

static void layer_activate(uint32_t now_ms)
{
    AppLayer *layer = &app.layer;
    Screen *screen = layer->screen;
    if (screen != top_screen()) {
        layer->kind = LAYER_NONE;
        return;
    }
    if (layer->anchor == KEY_PLAY) {
        const ScreenLayerHooks *hooks = screen_layer_hooks(screen, KEY_PLAY);
        if (hooks != NULL && hooks->begin != NULL && hooks->begin(screen, now_ms)) {
            layer->kind = LAYER_SCREEN;
            layer->hooks = hooks;
            layer->changed = false;
            layer->fallback_long = false;
        } else {
            layer->kind = LAYER_NONE;
        }
    } else if (layer->anchor == KEY_MENU) {
        layer->kind = LAYER_BRIGHTNESS;
        layer->brightness_original = app.settings.settings.brightness;
        layer->brightness_preview = app.settings.settings.brightness;
        layer->changed = false;
        layer->fallback_long = true;
    } else if (layer->anchor == KEY_BACK) {
        if (screen == &app.screens.now_playing.screen && player_status(&app.player).has_track) {
            PlayerStatus status = player_status(&app.player);
            layer->kind = LAYER_MODES;
            layer->mode_shuffle = (uint8_t)status.shuffle;
            layer->mode_repeat = (uint8_t)status.repeat;
            layer->mode_last = 0;
            layer->touched = false;
            layer->changed = false;
            layer->fallback_long = true;
        } else {
            ListView *list = layer_page_list(screen);
            if (list != NULL) {
                layer->kind = LAYER_PAGE;
                layer->list = list;
                layer->original_selected = list->selected;
                layer->original_top = list->top;
                layer->page_rows = list_view_rows(list);
                layer->changed = false;
                layer->fallback_long = true;
            } else {
                layer->kind = LAYER_NONE;
            }
        }
    }
    if (layer->kind >= LAYER_SCREEN) {
        app.full_render = true;
        app.frame_stable = false;
        app.key_activity = true;
    }
}

static bool layer_transition(Key key, bool pressed, uint32_t time_ms)
{
    AppLayer *layer = &app.layer;
    if (layer->kind == LAYER_NONE) {
        if (pressed && layer_anchor_available(key)) {
            layer->kind = LAYER_HOLDING;
            layer->anchor = key;
            layer->anchor_at_ms = time_ms;
            layer->screen = top_screen();
            layer->fallback_long = false;
            return true;
        }
        return false;
    }
    if (layer->kind == LAYER_HOLDING) {
        if (key == layer->anchor) {
            if (!pressed) {
                if (deadline_reached(time_ms, layer->anchor_at_ms + layer_long_ms(key))) {
                    layer_activate(time_ms);
                    if (layer->kind >= LAYER_SCREEN) {
                        layer_finish(true, time_ms);
                    }
                } else {
                    Key anchor = layer->anchor;
                    layer->kind = LAYER_NONE;
                    key_tracker_key_down(&app.keys, anchor, time_ms);
                    key_tracker_key_up(&app.keys, anchor, time_ms);
                }
            }
            return true;
        }
        if (key == KEY_POWER && pressed) {
            layer->kind = LAYER_NONE;
            return false;
        }
        return false;
    }
    if (key == KEY_POWER) {
        layer_finish(false, time_ms);
        return false;
    }
    if (key == layer->anchor) {
        if (!pressed) {
            layer_finish(true, time_ms);
        }
        return true;
    }
    if (pressed) {
        layer->touched = true;
        bool cancel = (layer->kind == LAYER_PAGE || layer->kind == LAYER_MODES) ? key == KEY_PLAY
                                                                                : key == KEY_BACK;
        if (cancel) {
            layer_finish(false, time_ms);
            return true;
        }
    }
    if (key == KEY_VOLUME_UP || key == KEY_VOLUME_DOWN || key == KEY_WHEEL_UP ||
        key == KEY_WHEEL_DOWN) {
        if (pressed) {
            layer->adjust_key = key;
            layer->adjust_held = true;
            layer->adjust_pressed_ms = time_ms;
            layer->next_repeat_ms = time_ms + app.keys.config.timing.repeat_delay_ms;
            layer_adjust_key(key, false, time_ms);
        } else if (layer->adjust_held && layer->adjust_key == key) {
            layer->adjust_held = false;
        }
        return true;
    }
    return true;
}

static void layer_update(uint32_t now_ms)
{
    AppLayer *layer = &app.layer;
    if (layer->kind == LAYER_HOLDING) {
        if (deadline_reached(now_ms, layer->anchor_at_ms + layer_long_ms(layer->anchor))) {
            layer_activate(now_ms);
        }
        return;
    }
    if (layer->kind < LAYER_SCREEN) {
        return;
    }
    app.power.last_activity_ms = now_ms;
    app.power.awake_ms = now_ms;
    if (!app.display_on) {
        layer_finish(false, now_ms);
        return;
    }
    if (layer->adjust_held &&
        (layer->adjust_key == KEY_VOLUME_UP || layer->adjust_key == KEY_VOLUME_DOWN) &&
        deadline_reached(now_ms, layer->next_repeat_ms)) {
        layer_adjust_key(layer->adjust_key, true, now_ms);
        layer->next_repeat_ms = now_ms + app.keys.config.timing.repeat_interval_ms;
    }
}

static void layer_hud_box(Canvas *canvas, const Theme *theme, const char *text, bool top)
{
    TextStyle style = {.font = theme->fonts.body, .color = theme->colors->header_text};
    int width = text_width(style.font, text) + 2 * theme->metrics.padding;
    int max_width = theme->metrics.screen_width - 8;
    width = width < max_width ? width : max_width;
    int height = 24 < theme->metrics.screen_height ? 24 : theme->metrics.screen_height;
    int y = top ? theme->metrics.header_height + 4 : theme->metrics.screen_height - height - 10;
    if (y < 0) {
        y = 0;
    }
    Rect area = {(theme->metrics.screen_width - width) / 2, y, width, height};
    box_draw(canvas, theme->colors, &theme->boxes->toast, area);
    Rect inner = {area.x + 1, area.y + 1, area.width - 2, area.height - 2};
    label_draw(canvas, style,
               (Label){.area = label_centered_area(style.font, inner, text), .text = text});
}

static Rect layer_center_card(const Theme *theme, int height, int width)
{
    int screen_width = theme->metrics.screen_width;
    int screen_height = theme->metrics.screen_height;
    width = width < screen_width - 16 ? width : screen_width - 16;
    height = height < screen_height - 16 ? height : screen_height - 16;
    return (Rect){(screen_width - width) / 2, (screen_height - height) / 2, width, height};
}

static Rect layer_standard_card(Canvas *canvas, const Theme *theme)
{
    Rect card = layer_center_card(theme, 132, 112);
    box_draw(canvas, theme->colors, &theme->boxes->toast, card);
    return card;
}

static Rect layer_card_icon_area(Rect card)
{
    return (Rect){card.x, card.y + 14, card.width, 44};
}

static void layer_card_label(Canvas *canvas, const Theme *theme, Rect card, const char *text)
{
    Rect area = {card.x + 4, card.y + 62, card.width - 8, 20};
    TextStyle style = {.font = theme->fonts.body, .color = theme->colors->text_secondary};
    label_draw(canvas, style,
               (Label){.area = label_centered_area(style.font, area, text), .text = text});
}

static void layer_draw_brightness_card(Canvas *canvas, const Theme *theme)
{
    Rect card = layer_standard_card(canvas, theme);
    int level = app.layer.brightness_preview;
    if (level < SETTINGS_BRIGHTNESS_MIN) {
        level = SETTINGS_BRIGHTNESS_MIN;
    }
    if (level > SETTINGS_BRIGHTNESS_MAX) {
        level = SETTINGS_BRIGHTNESS_MAX;
    }
    icon_draw_mode(canvas, layer_card_icon_area(card), theme->colors->header_text,
                   MODE_ICON_BRIGHTNESS, (uint8_t)level, 4);
    layer_card_label(canvas, theme, card, i18n_text(STR_SETTINGS_BRIGHTNESS));
    enum {
        SEGMENTS = 10,
        SEG_WIDTH = 7,
        SEG_HEIGHT = 10,
        SEG_GAP = 2
    };
    int width = SEGMENTS * SEG_WIDTH + (SEGMENTS - 1) * SEG_GAP;
    int left = card.x + (card.width - width) / 2;
    int top = card.y + 99;
    for (int segment = 0; segment < SEGMENTS; segment++) {
        Color color = segment < level ? theme->colors->header_text : theme->colors->text_tertiary;
        canvas_fill_rect(canvas,
                         (Rect){left + segment * (SEG_WIDTH + SEG_GAP), top, SEG_WIDTH, SEG_HEIGHT},
                         color);
    }
}

static const StringId MODE_STATE_IDS[3] = {
    [SHUFFLE_OFF] = STR_OFF,
    [SHUFFLE_SONGS] = STR_SETTINGS_SONGS,
    [SHUFFLE_ALBUMS] = STR_MENU_ALBUMS,
};

static const StringId REPEAT_STATE_IDS[3] = {
    [REPEAT_OFF] = STR_OFF,
    [REPEAT_ONE] = STR_SETTINGS_ONE,
    [REPEAT_ALL] = STR_SETTINGS_ALL,
};

static void layer_draw_modes_card(Canvas *canvas, const Theme *theme)
{
    Rect card = layer_standard_card(canvas, theme);
    bool shuffle = app.layer.mode_last != 0;
    uint8_t mode = shuffle ? app.layer.mode_shuffle : app.layer.mode_repeat;
    icon_draw_mode(canvas, layer_card_icon_area(card), theme->colors->header_text,
                   shuffle ? MODE_ICON_SHUFFLE : MODE_ICON_REPEAT, mode == REPEAT_ONE, 4);
    StringId action = shuffle ? STR_SETTINGS_SHUFFLE : STR_SETTINGS_REPEAT;
    StringId state = shuffle ? MODE_STATE_IDS[mode < SHUFFLE_MODE_COUNT ? mode : 0]
                             : REPEAT_STATE_IDS[mode < REPEAT_MODE_COUNT ? mode : 0];
    layer_card_label(canvas, theme, card, i18n_text(action));
    Rect state_area = {card.x + 4, card.y + 86, card.width - 8, 24};
    TextStyle state_style = {.font = theme->fonts.title,
                             .color = mode == 0 ? theme->colors->text_secondary
                                                : theme->colors->header_text};
    label_draw(canvas, state_style,
               (Label){.area = label_centered_area(state_style.font, state_area, i18n_text(state)),
                       .text = i18n_text(state)});
}

static void layer_draw_hud(Canvas *canvas, const Theme *theme)
{
    if (!app.layer.touched) {
        return;
    }
    char text[STATUS_BAR_SLEEP_CAPACITY + 32];
    if (app.layer.kind == LAYER_BRIGHTNESS) {
        layer_draw_brightness_card(canvas, theme);
    } else if (app.layer.kind == LAYER_MODES) {
        layer_draw_modes_card(canvas, theme);
    } else if (app.layer.kind == LAYER_PAGE && app.layer.list != NULL) {
        int count = layer_count(app.layer.list);
        if (count <= 0) {
            return;
        }
        char selected[12];
        char total[12];
        StringBuilder left = string_builder_make(selected, sizeof selected);
        string_builder_append_unsigned(&left, (uint32_t)(app.layer.list->selected + 1));
        StringBuilder all = string_builder_make(total, sizeof total);
        string_builder_append_unsigned(&all, (uint32_t)count);
        StringBuilder builder = string_builder_make(text, sizeof text);
        const char *arguments[] = {selected, total};
        i18n_format(&builder, STR_MENU_POSITION_OF, arguments, 2);
        int rows = list_view_rows(app.layer.list);
        int in_view = app.layer.list->selected - app.layer.list->top;
        layer_hud_box(canvas, theme, text, in_view >= rows / 2);
    }
}

static void reset_sleep_fade(void)
{
    app.sleep_fading = false;
    app.sleep_fade_percent = 100;
    hal_audio_set_fade(100);
}

static void start_sleep_fade(uint32_t now_ms)
{
    app.sleep_fading = true;
    app.sleep_fade_start_ms = now_ms;
    app.sleep_fade_percent = 100;
    power_policy_cancel_sleep_timer(&app.power);
    app.power.display_on = false;
    if (app.display_on) {
        set_display(false);
        save_settings();
    }
    hal_audio_set_fade(100);
}

static void update_auto_battery_saver(HalBattery battery, uint32_t now_ms)
{
    bool was = app.auto_battery_saver;
    if (battery.usb_power || battery.charging) {
        app.auto_battery_saver = false;
    } else if (battery.known) {
        if (battery.percent <= AUTO_SAVER_ENTER_PERCENT) {
            app.auto_battery_saver = true;
        } else if (battery.percent >= AUTO_SAVER_EXIT_PERCENT) {
            app.auto_battery_saver = false;
        }
    }
    if (app.auto_battery_saver != was) {
        sync_effective_power_mode();
        if (app.display_on) {
            toast_show(&app.toast, power_mode_name(app.effective_power_mode), now_ms);
        }
    }
}

static void dispatch_key_events(uint32_t now_ms)
{
    KeyEvent event;
    while (!app.powered_off && key_tracker_next_event(&app.keys, &event)) {
        app.key_activity = true;
        if (app.sleep_fading) {
            reset_sleep_fade();
        }
        if (ignored_power_tap(event)) {
            continue;
        }
#ifdef ECHO_NEO
        if (neo_volume_key(&event)) {
            power_policy_wake(&app.power, now_ms);
            continue;
        }
#endif
        PowerKeyOutcome outcome = power_policy_key(&app.power, event, now_ms);
        if (outcome.shutdown) {
            shut_down(GOODBYE_TEXT, true);
        } else if (!mapped_playback(event, now_ms)) {
            if (outcome.background) {
                run_background(event);
            } else if (!outcome.consumed) {
                dispatch_to_screen(event, now_ms);
            }
        }
    }
}

static bool battery_empty(uint32_t now_ms)
{
    if (!deadline_reached(now_ms, app.battery_check_ms)) {
        return false;
    }
    app.battery_check_ms = now_ms + BATTERY_CHECK_MS;
    HalBattery battery = hal_power_battery();
    app.usb_power = battery.usb_power;
    update_auto_battery_saver(battery, now_ms);
    LowBatteryReading reading = {
        .known = battery.known, .millivolts = battery.millivolts, .usb_power = battery.usb_power};
    return low_battery_update(&app.low_battery, reading, now_ms);
}

static void keep_awake_while_busy(uint32_t now_ms)
{
    if (app.usb_power || app.player.state == PLAYER_PLAYING) {
        power_policy_stay_awake(&app.power, now_ms);
    }
}

static void update_power(uint32_t now_ms)
{
    if (app.charging) {
        return;
    }
    if (!app.saying_goodbye && battery_empty(now_ms)) {
        shut_down(i18n_text(STR_BOOT_BATTERY_LOW), false);
        return;
    }
    if (app.sleep_fading) {
        uint32_t elapsed = now_ms - app.sleep_fade_start_ms;
        if (elapsed >= SLEEP_FADE_MS) {
            app.sleep_fading = false;
            app.sleep_fade_percent = 0;
            hal_audio_set_fade(0);
            shut_down(GOODBYE_TEXT, false);
            return;
        }
        uint8_t percent = (uint8_t)(100u - elapsed * 100u / SLEEP_FADE_MS);
        if (percent != app.sleep_fade_percent) {
            app.sleep_fade_percent = percent;
            hal_audio_set_fade(percent);
        }
        return;
    }
    if (app.saying_goodbye) {
        return;
    }
    if (app.power.sleep_timer_active && deadline_reached(now_ms, app.power.sleep_deadline_ms)) {
        start_sleep_fade(now_ms);
        return;
    }
    keep_awake_while_busy(now_ms);
    if (power_policy_update(&app.power, now_ms)) {
        shut_down(GOODBYE_TEXT, false);
        return;
    }
    if (app.power.display_on == app.display_on) {
        return;
    }
    set_display(app.power.display_on);
    if (!app.display_on) {
        save_settings();
    } else {
        show_now_playing(now_ms);
    }
}

static void update_screen(uint32_t now_ms)
{
    Screen *screen = top_screen();
    if (screen->update != NULL) {
        screen->update(screen->context, now_ms);
    }
}

static void draw_fade(Canvas *canvas, const Fade *fade, const char *text)
{
    const Theme *theme = current_theme();
    Rect screen = whole_screen();
    Color color =
        color_blend(theme->colors->background, theme->colors->text, fade_alpha(fade, app.now_ms));
    TextStyle style = {.font = theme->fonts.title, .color = color};
    label_draw(canvas, style,
               (Label){.area = label_centered_area(style.font, screen, text), .text = text});
}

static bool draw_running_fade(Canvas *canvas)
{
    if (app.saying_goodbye) {
        draw_fade(canvas, &app.goodbye, app.goodbye_text);
        return true;
    }
    if (!fade_finished(&app.splash, app.now_ms)) {
        draw_fade(canvas, &app.splash, SPLASH_TEXT);
        return true;
    }
    return false;
}

static void draw_shifted(Screen *screen, Canvas *canvas, int x, Rect area)
{
    Canvas shifted = canvas_shifted(canvas, x, area);
    if (!rect_is_empty(shifted.clip)) {
        screen->draw(screen->context, &shifted);
    }
}

__attribute__((noinline)) static Theme dressed_theme(const Screen *screen)
{
    Theme theme = *current_theme();
    const ThemeColors *face = screen == &app.screens.now_playing.screen
                                  ? now_playing_face_colors(&app.screens.now_playing)
                              : screen == &app.screens.home.screen ? now_playing_home_colors()
                                                                   : NULL;
    if (face != NULL) {
        theme.colors = face;
    }
    return theme;
}

static const Screen *chrome_screen(const Screen *top)
{
    bool leaving = slide_running() && !slide_shows_arriving_title(&app.slide, app.now_ms);
    return leaving ? app.leaving : top;
}

static void draw_slide(Canvas *canvas, Screen *arriving)
{
    const Theme *theme = current_theme();
    Screen *leaving = app.leaving;
    bool whole = arriving->full_screen || leaving->full_screen;
    Rect area = whole ? whole_screen() : theme_content_area(theme);
    int width = theme->metrics.screen_width;
    draw_shifted(leaving, canvas, slide_leaving_x(&app.slide, app.now_ms, width), area);
    draw_shifted(arriving, canvas, slide_arriving_x(&app.slide, app.now_ms, width), area);
    if (!whole) {
        const Screen *titled = chrome_screen(arriving);
        Theme dressed = dressed_theme(titled);
        header_draw(canvas, &dressed, titled->title);
    }
}

static void draw_frame(void *context, Canvas *canvas)
{
    const AppState *state = context;
    if (draw_running_fade(canvas)) {
        return;
    }
    Screen *screen = screen_stack_top(&state->stack);
    if (slide_running()) {
        draw_slide(canvas, screen);
    } else {
        screen->draw(screen->context, canvas);
    }
    if (!screen->full_screen) {
        Theme dressed = dressed_theme(chrome_screen(screen));
        status_bar_draw(canvas, &dressed, state->status_bar);
    }
    layer_draw_hud(canvas, current_theme());
    toast_draw(&state->toast, canvas, current_theme());
    if (state->options.show_frame_time) {
        FrameBreakdown breakdown = {
            .total_us = frame_stats_average_us(&state->frame_stats),
            .update_us = frame_stats_average_us(&state->update_stats),
            .draw_us = frame_stats_average_us(&state->draw_stats),
            .send_us = frame_stats_average_us(&state->send_stats),
        };
        frame_overlay_draw(canvas, current_theme(), breakdown, hal_audio_stats());
    }
}

static void write_to_display(void *context, Rect area, const Color *pixels)
{
    (void)context;
    Rect changed;
    uint32_t audio_started_us = hal_clock_microseconds();
    hal_audio_service();
    uint32_t hash_started_us = hal_clock_microseconds();
    draw_profile_add(DRAW_PART_AUDIO, hash_started_us - audio_started_us);
    bool any_changed = frame_diff_changed(&app.frame_diff, area, pixels, &changed);
    app.frame_changed |= any_changed;
    draw_profile_add(DRAW_PART_HASH, hal_clock_microseconds() - hash_started_us);
    if (!any_changed) {
        return;
    }
    const Color *first_row = pixels + (size_t)(changed.y - area.y) * (size_t)area.width;
    for (int sent = 0; sent < changed.height; sent += SEND_ROWS) {
        int rows = changed.height - sent < SEND_ROWS ? changed.height - sent : SEND_ROWS;
        uint32_t started_us = hal_clock_microseconds();
        hal_display_write(changed.x, changed.y + sent, changed.width, rows,
                          first_row + (size_t)sent * (size_t)area.width);
        app.send_us += hal_clock_microseconds() - started_us;
        hal_audio_service();
    }
}

static StatusPlayback playback_of(PlayerState state)
{
    switch (state) {
    case PLAYER_PLAYING:
        return STATUS_PLAYBACK_PLAYING;
    case PLAYER_PAUSED:
        return STATUS_PLAYBACK_PAUSED;
    case PLAYER_IDLE:
        return STATUS_PLAYBACK_NONE;
    }
    return STATUS_PLAYBACK_NONE;
}

static StatusRepeat repeat_of(RepeatMode repeat)
{
    return repeat == REPEAT_ONE   ? STATUS_REPEAT_ONE
           : repeat == REPEAT_ALL ? STATUS_REPEAT_ALL
                                  : STATUS_REPEAT_OFF;
}

static uint32_t sleep_seconds_left(uint32_t now_ms)
{
    if (!app.power.sleep_timer_active) {
        return 0;
    }
    int32_t remaining = (int32_t)(app.power.sleep_deadline_ms - now_ms);
    return remaining > 0 ? (uint32_t)(remaining + 999) / 1000u : 0;
}

static StatusBarState current_status_bar(void)
{
    HalBattery battery = hal_power_battery();
    PlayerStatus status = player_status(&app.player);
    return (StatusBarState){
        .playback = playback_of(status.state),
        .play_modes = app.settings.settings.options[OPTION_PLAY_MODE_ICONS] == PLAY_MODE_ICONS_ON,
        .shuffle = status.shuffle != SHUFFLE_OFF,
        .repeat = repeat_of(status.repeat),
        .battery_known = battery.known,
        .battery_percent = battery.percent,
        .charging = battery.charging,
        .hide_percent = app.settings.settings.options[OPTION_BATTERY] != 0,
        .power_mode = app.effective_power_mode == POWER_MODE_BATTERY_SAVER ? STATUS_POWER_SAVER
                      : app.effective_power_mode == POWER_MODE_MAX_PERFORMANCE
                          ? STATUS_POWER_PERFORMANCE
                          : STATUS_POWER_NORMAL,
        .sleep_timer = app.power.sleep_timer_active,
        .sleep_seconds = sleep_seconds_left(hal_clock_milliseconds()),
    };
}

static void paint_backdrop(void *context, Canvas *canvas)
{
    (void)context;
    backdrop_paint(canvas, current_theme(), canvas->clip);
}

static void render_rect(FrameDrawer drawer, bool drawer_paints_everything, int strip_height,
                        Rect area)
{
    theme_store_watch_assets();
    const Wallpaper *wallpaper = current_theme()->wallpaper;
    bool papered = wallpaper != NULL && wallpaper->ready;
    StripRenderer renderer = {
        .strip_pixels = strip_pixels,
        .screen_width = current_theme()->metrics.screen_width,
        .screen_height = current_theme()->metrics.screen_height,
        .strip_height = strip_height,
        .background = current_theme()->colors->background,
        .backdrop = {.draw = papered ? paint_backdrop : NULL},
        .drawer_paints_everything = drawer_paints_everything,
    };
    FrameSink sink = {.write = write_to_display, .context = NULL};
    strip_renderer_render_area(&renderer, drawer, sink, area);
    hal_display_present();
}

static void render(FrameDrawer drawer, bool drawer_paints_everything, int strip_height)
{
    render_rect(drawer, drawer_paints_everything, strip_height,
                (Rect){0, 0, current_theme()->metrics.screen_width,
                       current_theme()->metrics.screen_height});
}

static void schedule_render(uint32_t at_ms)
{
    if (!app.render_scheduled || (int32_t)(at_ms - app.idle_render_ms) < 0) {
        app.idle_render_ms = at_ms;
        app.render_scheduled = true;
    }
}

static bool status_bar_differs(const StatusBarState *first, const StatusBarState *second)
{
    return first->playback != second->playback || first->play_modes != second->play_modes ||
           first->shuffle != second->shuffle || first->repeat != second->repeat ||
           first->battery_known != second->battery_known ||
           first->battery_percent != second->battery_percent ||
           first->charging != second->charging || first->hide_percent != second->hide_percent ||
           first->power_mode != second->power_mode || first->sleep_timer != second->sleep_timer ||
           first->sleep_seconds != second->sleep_seconds;
}

static void render_frame(void)
{
    uint32_t now_ms = hal_clock_milliseconds();
    bool animations = settings_animations_on(app.settings.settings.options) &&
                      app.effective_power_mode != POWER_MODE_BATTERY_SAVER;
    marquee_set_enabled(animations);
    uint32_t started_us = hal_clock_microseconds();
    app.send_us = 0;
    app.frame_changed = false;
    StatusBarState bar = current_status_bar();
    if (!app.status_bar_valid || status_bar_differs(&app.status_bar, &bar)) {
        app.full_render = true;
    }
    app.status_bar = bar;
    app.status_bar_valid = true;
    if (app.toast.visible != app.toast_was_visible) {
        app.full_render = true;
    }
    bool screen_paints = top_screen()->paints_every_pixel && !fade_running() && !slide_running();
    marquee_frame_start();
    Rect damage;
    bool partial = !app.full_render && !slide_running() && !fade_running() && !app.toast.visible &&
                   top_screen()->damage != NULL &&
                   top_screen()->damage(top_screen()->context, &damage) && !rect_is_empty(damage);
    if (partial) {
        render_rect((FrameDrawer){.draw = draw_frame, .context = &app}, screen_paints, STRIP_HEIGHT,
                    damage);
    } else {
        render((FrameDrawer){.draw = draw_frame, .context = &app}, screen_paints, STRIP_HEIGHT);
    }
    uint32_t render_us = hal_clock_microseconds() - started_us;
    frame_stats_record(&app.send_stats, app.send_us);
    frame_stats_record(&app.draw_stats, render_us - app.send_us);
    draw_profile_finish_frame();
    if (app.key_activity) {
        uint32_t hold = top_screen() == &app.screens.now_playing.screen ? NOW_PLAYING_ACTIVITY_MS
                                                                        : ACTIVITY_RENDER_MS;
        app.activity_until_ms = now_ms + hold;
    }
    app.render_scheduled = false;
    app.frame_stable = true;
    if (slide_running() || fade_running()) {
        schedule_render(now_ms + ANIMATION_FRAME_MS);
    } else if (animations && app.frame_changed && top_screen() == &app.screens.cover_flow.screen) {
        schedule_render(now_ms + ANIMATION_FRAME_MS);
    }
    uint32_t marquee_wait_ms = marquee_frame_wait_ms();
    if (marquee_wait_ms > 0) {
        schedule_render(now_ms + marquee_wait_ms);
    }
    if (app.toast.visible) {
        schedule_render(app.toast.until_ms);
    }
    if ((int32_t)(app.activity_until_ms - now_ms) > 0) {
        schedule_render(now_ms + IDLE_RENDER_MS);
    }
    if (top_screen() == &app.screens.now_playing.screen) {
        PlayerStatus status = player_status(&app.player);
        if (status.state == PLAYER_PLAYING && status.has_track) {
            uint32_t wait = NOW_PLAYING_REFRESH_MS - status.position_ms % NOW_PLAYING_REFRESH_MS;
            uint32_t delay = wait < 50 ? 50 : wait;
            uint32_t next_lyric =
                now_playing_next_lyric_ms(&app.screens.now_playing, status.position_ms);
            if (next_lyric != UINT32_MAX) {
                uint32_t until_lyric = next_lyric - status.position_ms;
                if (until_lyric < 20) {
                    until_lyric = 20;
                }
                if (until_lyric < delay) {
                    delay = until_lyric;
                }
            }
            schedule_render(now_ms + delay);
        }
    }
    if (animations && top_screen() == &app.screens.home.screen) {
        if (app.screens.home_art.searching) {
            schedule_render(now_ms + IDLE_RENDER_MS);
        } else if (app.screens.home_art.next_change_ms != 0) {
            schedule_render(app.screens.home_art.next_change_ms);
        }
    }
    if (top_screen() == &app.screens.test_pattern.screen) {
        schedule_render(now_ms + IDLE_RENDER_MS);
    }
    if (app.display_on && app.power.sleep_timer_active) {
        int32_t remaining = (int32_t)(app.power.sleep_deadline_ms - now_ms);
        uint32_t wait = remaining > 0 ? (uint32_t)remaining % 1000u : 0;
        schedule_render(now_ms + (wait == 0 ? 1000 : wait));
    }
    schedule_render(now_ms + BATTERY_REFRESH_MS);
    app.full_render = false;
    app.toast_was_visible = app.toast.visible;
}

static void flush_save(void)
{
    if (!app.player.save_pending || slide_running() || fade_running()) {
        return;
    }
    hal_audio_service();
    player_flush_save(&app.player);
}

static bool frame_needed(uint32_t now_ms)
{
    bool busy = app.key_activity || app.options.show_frame_time || app.light_after_frame ||
                !app.frame_stable;
    return busy || (app.render_scheduled && deadline_reached(now_ms, app.idle_render_ms));
}

static void draw_notice(void *context, Canvas *canvas)
{
    Screen *screen = context;
    screen->draw(screen->context, canvas);
}

static void apply_safe_start_volume(void)
{
    uint8_t volume = player_status(&app.player).volume;
    uint8_t safe = settings_safe_start_volume(&app.settings.settings, volume);
    if (safe >= volume) {
        return;
    }
    player_change_volume(&app.player, (int)safe - (int)volume);
    toast_show(&app.toast, i18n_text(STR_VOLUME_LOWERED), app.now_ms);
}
static void start_playback(void)
{
    cover_cache_close(&app.covers);
    library_store_open(&app.library);
    player_init(&app.player, &app.library.library);
    settings_store_restore_playback(&app.settings, &app.player, hal_clock_microseconds());
    player_restore(&app.player);
    apply_safe_start_volume();
    favorites_store_load(&app.favorites, &app.library.library);
    spoken_store_load(&app.spoken, &app.library.library);
    player_set_resume(&app.player, spoken_store_resume(&app.spoken));
    cover_cache_open(&app.covers, &app.library.library);
}

static void start_hardware(uint32_t now_ms)
{
    power_policy_init(&app.power, settings_screen_timeout_ms(&app.settings.settings), now_ms);
    power_policy_set_auto_off(&app.power, settings_auto_off_ms(&app.settings.settings), now_ms);
    settings_store_apply_hardware(&app.settings.settings);
    equalizer_store_apply(&app.equalizer);
    set_display(true);
}

static void open_start_screen(uint32_t now_ms)
{
    Screen *path[START_PATH_CAPACITY];
    int count = app_screens_start_path(&app.screens, app.settings.settings.start_screen, path);
    for (int index = 0; index < count; index++) {
        screen_stack_apply(&app.stack, screen_action_push(path[index]), now_ms);
    }
}

static void start_screens(uint32_t now_ms)
{
    AppScreensContext context = {
        .options = &app.options,
        .theme = &app.theme,
        .stage_theme = &app.stage_theme,
        .store = &app.library,
        .player = &app.player,
        .spoken = &app.spoken,
        .settings = &app.settings,
        .favorites = &app.favorites,
        .power = &app.power,
        .toast = &app.toast,
        .covers = &app.covers,
        .rescan_requested = &app.rescan_requested,
        .equalizer = &app.equalizer,
        .power_mode = &app.effective_power_mode,
    };
    Screen *root = app_screens_init(&app.screens, context);
    screen_stack_init(&app.stack, root, now_ms);
    open_start_screen(now_ms);
    use_screen_key_behaviors();
}

static void report_card_files(CardFilesReport files, uint32_t now_ms)
{
    if (files.card_full) {
        toast_show(&app.toast, i18n_text(STR_BOOT_CARD_FULL), now_ms);
    }
    if (files.library_created) {
        app.rescan_requested = true;
    } else if (music_check_firmware_is_new()) {
        app.music_check_requested = true;
    }
}

static void show_card_setup(void)
{
    app_show_notice("EchoPod", i18n_text(STR_BOOT_CARD_SETUP));
}

ECHO_STARTUP_CODE static void apply_language(Language language)
{
    uint8_t slot = (uint32_t)language < LANGUAGE_COUNT ? LANGUAGE_PACK_SLOTS[language] : 0xFF;
    if (slot == 0xFF) {
        slot = 0;
    }
    const uint8_t *pack;
    uint32_t size;
    if (!hal_language_pack(slot, &pack, &size) || !i18n_attach(pack, size)) {
        i18n_detach();
    }
}

ECHO_STARTUP_CODE static void start_up(void)
{
    uint32_t now_ms = hal_clock_milliseconds();
    apply_language(LANGUAGE_ENGLISH);
    key_tracker_init(&app.keys, &KEY_CONFIG);
    frame_stats_reset(&app.frame_stats);
    frame_stats_reset(&app.update_stats);
    frame_stats_reset(&app.draw_stats);
    frame_stats_reset(&app.send_stats);
    draw_profile_use_clock(hal_clock_microseconds);
    app.options = (AppOptions){.show_frame_time = false, .ignore_power_taps = false};
    app.stack.depth = 0;
    app.toast = (Toast){.visible = false};
    app.layer = (AppLayer){0};
    app.powered_off = false;
    app.charging = false;
    app.frame_stable = false;
    app.full_render = true;
    app.key_activity = false;
    app.idle = false;
    app.saying_goodbye = false;
    app.goodbye_text = GOODBYE_TEXT;
    app.auto_battery_saver = false;
    app.sleep_fading = false;
    app.sleep_fade_percent = 100;
    hal_audio_set_fade(100);
    low_battery_init(&app.low_battery);
    app.battery_check_ms = now_ms;
    app.splash = (Fade){.active = false};
    app.now_ms = now_ms;
    CardFilesReport files = card_files_prepare(show_card_setup);
    settings_store_load(&app.settings);
    app.effective_power_mode = app.settings.settings.power_mode;
    adopt_face_theme();
    theme_store_start(app.settings.settings.options[OPTION_THEME]);
    hal_power_confirm_start(app.settings.settings.options[OPTION_POWER_ON] == POWER_ON_HOLD);
    clock_store_start(&app.clock, &app.settings.settings, now_ms);
    app.history.clock = &app.clock.clock;
    apply_language(app.settings.settings.language);
    apply_orientation();
    equalizer_store_load(&app.equalizer);
    start_playback();
    start_hardware(now_ms);
    start_screens(now_ms);
    report_card_files(files, now_ms);
    if (hal_power_take_usb_start()) {
        start_charging(now_ms);
    }
}

ECHO_STARTUP_ENTRY const AppStartup APP_STARTUP = {.magic = APP_STARTUP_MAGIC,
                                                   .start = start_up,
                                                   .read_equalizer = equalizer_store_read_file,
                                                   .decode_theme = theme_package_decode,
                                                   .load_favorites = favorites_store_load};

const AppStartup *app_startup_borrow(void)
{
    const AppStartup *startup = hal_system_load_startup();
    if (startup != NULL && startup->magic == APP_STARTUP_MAGIC) {
        return startup;
    }
    hal_system_release_startup();
    return NULL;
}

void app_startup_return(void)
{
    hal_system_release_startup();
}

static void refuse_to_start(void)
{
    bool updated = hal_system_restart_pending();
    app_show_notice("EchoPod", updated ? i18n_text(STR_RESCAN_RESTART_NEEDED) : START_CODE_MISSING);
    app.now_ms = hal_clock_milliseconds();
}

static void switch_off_after_refusal(void)
{
    if (hal_clock_milliseconds() - app.now_ms < START_REFUSAL_MS) {
        return;
    }
    app.start_refused = false;
    app.powered_off = true;
    hal_power_off();
}

void app_start(void)
{
    const AppStartup *startup = hal_system_load_startup();
    bool usable = startup != NULL && startup->magic == APP_STARTUP_MAGIC;
    if (usable) {
        startup->start();
    }
    hal_system_release_startup();
    app.start_refused = !usable;
    if (!usable) {
        refuse_to_start();
    }
}

static void number_text(char *text, size_t capacity, uint32_t value)
{
    StringBuilder builder = string_builder_make(text, capacity);
    string_builder_append_unsigned(&builder, value);
}

static void show_rescan_progress(uint32_t files, uint32_t tracks)
{
    static uint32_t shown_ms;
    uint32_t now_ms = hal_clock_milliseconds();
    if (files > 1 && now_ms - shown_ms < RESCAN_PROGRESS_MS) {
        return;
    }
    shown_ms = now_ms;
    static char text[PROGRESS_TEXT_CAPACITY];
    char count[NUMBER_CAPACITY];
    number_text(count, sizeof count, tracks);
    const char *arguments[] = {count};
    StringBuilder builder = string_builder_make(text, sizeof text);
    i18n_format(&builder, STR_RESCAN_TRACKS_SO_FAR, arguments, 1);
    app_show_notice(i18n_text(STR_RESCAN_TITLE), text);
}

static void show_cover_progress(uint32_t done, uint32_t total)
{
    static uint32_t shown_ms;
    uint32_t now_ms = hal_clock_milliseconds();
    if (done > 0 && done < total && now_ms - shown_ms < RESCAN_PROGRESS_MS) {
        return;
    }
    shown_ms = now_ms;
    static char text[PROGRESS_TEXT_CAPACITY];
    char finished[NUMBER_CAPACITY];
    char albums[NUMBER_CAPACITY];
    number_text(finished, sizeof finished, done);
    number_text(albums, sizeof albums, total);
    const char *arguments[] = {finished, albums};
    StringBuilder builder = string_builder_make(text, sizeof text);
    i18n_format(&builder, STR_RESCAN_ALBUMS_PROGRESS, arguments, 2);
    app_show_notice(i18n_text(STR_RESCAN_COVERS_TITLE), text);
}

static void explain_refusals(uint32_t now_ms)
{
    static char text[MESSAGE_TEXT_CAPACITY];
    uint32_t count = app.player.refusal_count;
    bool fresh = count > app.shown_refusals;
    app.shown_refusals = count;
    if (fresh) {
        player_refusal_text(app.player.refusal, text, sizeof text);
        toast_show(&app.toast, text, now_ms);
    }
}

static void run_rescan(void)
{
    listen_history_close(&app.history, hal_clock_milliseconds());
    app_show_notice(i18n_text(STR_RESCAN_TITLE), i18n_text(STR_RESCAN_STARTING));
    RescanProgress progress = {show_rescan_progress, show_cover_progress};
    RescanOutcome outcome = library_rescan_run(progress);
    static char message[MESSAGE_TEXT_CAPACITY];
    const char *text = library_rescan_message(outcome, message, sizeof message);
    if (outcome.result == SCAN_OK) {
        music_check_remember(music_check_fingerprint());
        app_start();
    }
    app_wake();
    toast_show(&app.toast, text, hal_clock_milliseconds());
}

void app_release_audio(void)
{
    if (history_on()) {
        listen_history_note_computer(&app.history, hal_clock_milliseconds());
    }
    spoken_store_flush(&app.spoken, player_status(&app.player), hal_clock_milliseconds());
    player_release_output(&app.player);
}

struct ListenHistory *app_history_to_export(void)
{
    return history_on() ? &app.history : NULL;
}

void app_remember_dac_volume(uint8_t level)
{
    app.settings.settings.dac_volume = level;
    settings_store_save(&app.settings);
}

uint32_t app_dac_keys_start(void)
{
    key_tracker_init(&app.keys, &DAC_KEY_CONFIG);
    app.dac_volume_until_ms = hal_clock_milliseconds();
    return settings_screen_timeout_ms(&app.settings.settings);
}

static AppDacKey dac_key_of(NowPlayingCommand command)
{
    switch (command) {
    case NOW_PLAYING_VOLUME_UP:
        return APP_DAC_KEY_VOLUME_UP;
    case NOW_PLAYING_VOLUME_DOWN:
        return APP_DAC_KEY_VOLUME_DOWN;
    case NOW_PLAYING_TOGGLE_PAUSE:
        return APP_DAC_KEY_PLAY_PAUSE;
    case NOW_PLAYING_NEXT:
        return APP_DAC_KEY_NEXT;
    case NOW_PLAYING_PREVIOUS:
        return APP_DAC_KEY_PREVIOUS;
    case NOW_PLAYING_HOME:
        return APP_DAC_KEY_LEAVE;
    default:
        return APP_DAC_KEY_NONE;
    }
}

static AppDacKey dac_key_for(KeyEvent event, uint32_t now_ms)
{
    if (event.key == KEY_POWER) {
        return event.gesture == KEY_GESTURE_PRESS ? APP_DAC_KEY_SCREEN : APP_DAC_KEY_NONE;
    }
    NowPlayingControls controls = now_playing_controls_of(app.settings.settings.options);
    controls.volume_shown = !deadline_reached(now_ms, app.dac_volume_until_ms);
    AppDacKey key = dac_key_of(now_playing_command_with(event, controls));
    if (key == APP_DAC_KEY_VOLUME_UP || key == APP_DAC_KEY_VOLUME_DOWN) {
        app.dac_volume_until_ms = now_ms + NOW_PLAYING_VOLUME_HOLD_MS;
    }
    return key;
}

AppDacKey app_dac_next_key(void)
{
    uint32_t now_ms = hal_clock_milliseconds();
    read_input();
    key_tracker_update(&app.keys, now_ms);
    KeyEvent event;
    while (key_tracker_next_event(&app.keys, &event)) {
        AppDacKey key = dac_key_for(event, now_ms);
        if (key != APP_DAC_KEY_NONE) {
            return key;
        }
    }
    return APP_DAC_KEY_NONE;
}

static int prompt_current(const void *context)
{
    const AppState *state = context;
    return state->prompt_default;
}

static void prompt_choose(void *context, int index)
{
    AppState *state = context;
    state->prompt_result = index;
}

void app_choice_show(const char *title, const StringId *options, int count, int current)
{
    app.prompt_default = current;
    app.prompt_result = -1;
    ChoiceConfig config = {.title = title,
                           .options = NULL,
                           .option_ids = options,
                           .option_count = count,
                           .current = prompt_current,
                           .choose = prompt_choose,
                           .context = &app,
                           .theme = current_theme()};
    Screen *screen = choice_screen_init(&app.prompt, config);
    app.now_ms = hal_clock_milliseconds();
    screen->enter(screen->context, app.now_ms);
    key_tracker_init(&app.keys, &KEY_CONFIG);
    key_tracker_set_behavior(&app.keys, KEY_PLAY, KEY_BEHAVIOR_PRESS);
    if (!app.display_on) {
        set_display(true);
    }
    app.frame_stable = false;
    app.full_render = true;
}

static void draw_prompt(void *context, Canvas *canvas)
{
    Screen *screen = context;
    screen->draw(screen->context, canvas);
}

static void follow_prompt_keys(uint32_t now_ms)
{
    KeyEvent event;
    Screen *screen = &app.prompt.screen;
    while (app.prompt_result < 0 && key_tracker_next_event(&app.keys, &event)) {
        app.key_activity = true;
        ScreenAction action = screen->handle_key(screen->context, event, now_ms);
        bool dismissed =
            action.type == SCREEN_ACTION_POP || action.type == SCREEN_ACTION_POP_TO_ROOT;
        if (dismissed && app.prompt_result < 0) {
            app.prompt_result = app.prompt_default;
        }
    }
}

int app_choice_step(void)
{
    uint32_t now_ms = hal_clock_milliseconds();
    app.now_ms = now_ms;
    app.idle = false;
    hal_audio_service();
    read_input();
    key_tracker_update(&app.keys, now_ms);
    update_button_lock(now_ms);
    follow_prompt_keys(now_ms);
    bool draw = app.display_on && (app.light_after_frame || app.key_activity || !app.frame_stable);
    if (draw) {
        Screen *screen = &app.prompt.screen;
        screen->update(screen->context, now_ms);
        render((FrameDrawer){.draw = draw_prompt, .context = screen}, false, STRIP_HEIGHT);
        light_after_first_frame();
        app.frame_stable = true;
    } else {
        app.idle = app.display_on;
    }
    app.key_activity = false;
    return app.prompt_result;
}

void app_choice_close(void)
{
    app.frame_stable = false;
    app.full_render = true;
    app_dac_keys_stop();
}

void app_dac_keys_stop(void)
{
    key_tracker_init(&app.keys, &KEY_CONFIG);
    if (screen_stack_depth(&app.stack) > 0) {
        use_screen_key_behaviors();
    }
}

void app_request_rescan(void)
{
    app.rescan_requested = true;
}

void app_request_rescan_if_music_changed(void)
{
    app.music_check_requested = true;
}

static void draw_charge(void *context, Canvas *canvas)
{
    (void)context;
    charge_screen_draw(canvas, current_theme(), app.charge_battery);
}

static void follow_charge_keys(uint32_t now_ms)
{
    KeyEvent event;
    while (app.charging && key_tracker_next_event(&app.keys, &event)) {
        app.key_activity = true;
        if (event.key == KEY_POWER && event.gesture == KEY_GESTURE_LONG_PRESS) {
            stop_charging(now_ms);
        } else {
            light_charge_screen(now_ms);
        }
    }
}

static void charge_step(uint32_t now_ms)
{
    follow_charge_keys(now_ms);
    player_flush_save(&app.player);
    if (!app.charging) {
        return;
    }
    if (deadline_reached(now_ms, app.battery_check_ms)) {
        app.battery_check_ms = now_ms + BATTERY_CHECK_MS;
        HalBattery previous = app.charge_battery;
        app.charge_battery = hal_power_battery();
        if (app.charge_battery.known != previous.known ||
            app.charge_battery.percent != previous.percent ||
            app.charge_battery.charging != previous.charging) {
            app.frame_stable = false;
            app.full_render = true;
        }
        if (!app.charge_battery.usb_power) {
            app.charging = false;
            power_off_now();
            return;
        }
    }
    if (app.display_on && deadline_reached(now_ms, app.charge_lit_until_ms)) {
        set_display(false);
    }
    use_wanted_clock();
    if (app.display_on) {
        bool draw = app.light_after_frame || app.key_activity || !app.frame_stable;
        if (draw) {
            render((FrameDrawer){.draw = draw_charge, .context = NULL}, true, STRIP_HEIGHT);
            light_after_first_frame();
            app.frame_stable = true;
        }
        app.idle = !draw;
    }
}

void app_step(void)
{
    if (app.powered_off) {
        return;
    }
    if (app.start_refused) {
        switch_off_after_refusal();
        app.idle = app.display_on;
        return;
    }
    app.idle = false;
    if (app.music_check_requested && fade_finished(&app.splash, hal_clock_milliseconds())) {
        app.music_check_requested = false;
        bool changed = hal_system_restart_pending();
        if (!changed) {
            app_show_notice(i18n_text(STR_RESCAN_MUSIC_TITLE), i18n_text(STR_RESCAN_CHECKING));
            changed = !music_check_unchanged() || !library_store_open(&app.library);
        }
        if (!changed) {
            music_check_note_firmware();
        }
        app.rescan_requested |= changed;
    }
    if (app.rescan_requested) {
        app.rescan_requested = false;
        run_rescan();
        return;
    }
    uint32_t started_us = hal_clock_microseconds();
    uint32_t now_ms = hal_clock_milliseconds();
    app.now_ms = now_ms;
    sync_effective_power_mode();
    hal_audio_service();
    read_input();
    key_tracker_update(&app.keys, now_ms);
    update_button_lock(now_ms);
    if (app.charging) {
        layer_abort(now_ms);
        charge_step(now_ms);
        app.key_activity = false;
        return;
    }
    layer_update(now_ms);
    if (fade_running()) {
        layer_abort(now_ms);
        drain_key_events();
    } else {
        dispatch_key_events(now_ms);
    }
    follow_orientation();
    sync_effective_power_mode();
    if (app.layer.kind != LAYER_NONE && app.layer.screen != top_screen()) {
        layer_abort(now_ms);
    }
    if (app.saying_goodbye && fade_finished(&app.goodbye, now_ms)) {
        finish_shut_down();
    }
    if (!app.powered_off) {
        clock_store_step(&app.clock, now_ms);
        player_update(&app.player, now_ms);
        PlayerStatus status = player_status(&app.player);
        if (!app.seen_status_valid || playback_changed(&app.seen_status, &status)) {
            app.seen_status = status;
            app.seen_status_valid = true;
            app.frame_stable = false;
            app.full_render = true;
        }
        if (app.key_activity || (int32_t)(app.activity_until_ms - now_ms) > 0 || slide_running() ||
            fade_running() || (int32_t)(now_ms - app.clock_check_ms) >= 500) {
            app.clock_check_ms = now_ms;
            use_wanted_clock();
        }
        spoken_store_follow(&app.spoken, status, now_ms);
        follow_history(&status, now_ms);
        explain_refusals(now_ms);
        update_power(now_ms);
    }
    if (app.powered_off) {
        return;
    }
    if (app.charging) {
        charge_step(now_ms);
        app.key_activity = false;
        return;
    }
    toast_update(&app.toast, now_ms);
    bool draw = app.display_on && frame_needed(now_ms);
    if (draw) {
        uint32_t update_started_us = hal_clock_microseconds();
        update_screen(now_ms);
        frame_stats_record(&app.update_stats, hal_clock_microseconds() - update_started_us);
        app.now_ms = hal_clock_milliseconds();
        render_frame();
        light_after_first_frame();
    } else {
        app.idle = app.display_on;
    }
    app.key_activity = false;
    flush_save();
    frame_stats_record(&app.frame_stats, hal_clock_microseconds() - started_us);
}

bool app_idle(void)
{
    return app.idle;
}

bool app_charging(void)
{
    return app.charging;
}
void app_reload_settings_files(void)
{
    settings_store_load(&app.settings);
    sync_effective_power_mode();
    theme_store_start(app.settings.settings.options[OPTION_THEME]);
    apply_orientation();
    settings_store_apply_hardware(&app.settings.settings);
    settings_store_restore_playback(&app.settings, &app.player, hal_clock_microseconds());
    equalizer_store_load(&app.equalizer);
    (void)equalizer_store_apply(&app.equalizer);
    const AppStartup *startup = app_startup_borrow();
    if (startup != NULL && startup->load_favorites != NULL) {
        startup->load_favorites(&app.favorites, &app.library.library);
    }
    app_startup_return();
    app.frame_stable = false;
    app.full_render = true;
}

void app_show_notice(const char *title, const char *message)
{
    MessageConfig config = {.title = title, .message = message, .theme = current_theme()};
    Screen *screen = message_screen_init(&app.notice, config);
    if (!app.display_on) {
        set_display(true);
    }
    app.full_render = true;
    render((FrameDrawer){.draw = draw_notice, .context = screen}, false, NOTICE_STRIP_HEIGHT);
    light_after_first_frame();
}

static void draw_dac(void *context, Canvas *canvas)
{
    dac_screen_draw(canvas, current_theme(), context);
}

void app_dac_show(const AppDacStatus *status)
{
    app.dac_status = *status;
    if (!app.display_on) {
        set_display(true);
    }
    app.full_render = true;
    render((FrameDrawer){.draw = draw_dac, .context = &app.dac_status}, true, NOTICE_STRIP_HEIGHT);
    light_after_first_frame();
}

void app_show_splash(void)
{
    app.now_ms = hal_clock_milliseconds();
    if (settings_animations_on(app.settings.settings.options)) {
        fade_start(&app.splash, app.now_ms, SPLASH_TIMING);
    } else {
        app.splash = (Fade){.active = false};
    }
    app.frame_stable = false;
    app.full_render = true;
}

void app_wake(void)
{
    uint32_t now_ms = hal_clock_milliseconds();
    power_policy_wake(&app.power, now_ms);
    clock_store_wake(&app.clock, now_ms);
    if (app.charging) {
        light_charge_screen(now_ms);
    }
}

const FrameStats *app_frame_stats(void)
{
    return &app.frame_stats;
}

const char *app_screen_title(void)
{
    return top_screen()->title;
}

int app_screen_depth(void)
{
    return screen_stack_depth(&app.stack);
}

void app_stop(void)
{
    if (!app.powered_off) {
        save_session();
    }
}

PlayerStatus app_player_status(void)
{
    return player_status(&app.player);
}

PowerMode app_effective_power_mode(void)
{
    return app.effective_power_mode;
}

void app_now_playing_layout(ThemeLayout *out)
{
    now_playing_builtin_layout(&app.screens.now_playing, out);
}

const char *app_now_playing_lyric(void)
{
    return now_playing_lyric(&app.screens.now_playing);
}

bool app_now_playing_shows_lyrics_page(void)
{
    return app.screens.now_playing.lyrics_view && now_playing_has_lyrics(&app.screens.now_playing);
}

const char *app_toast_text(void)
{
    return app.toast.visible ? app.toast.text : NULL;
}

const char *app_diagnostics_value(int index)
{
    const MenuItem *item = &app.screens.diagnostics_items[index];
    return item->value != NULL ? item->value(item->context) : NULL;
}

void app_forget_clock(void)
{
    app.clock.started = false;
}
