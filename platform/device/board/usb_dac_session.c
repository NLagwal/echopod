#include "usb_session.h"

#include <stddef.h>

#include "app/app.h"
#include "board.h"
#include "device/usb_audio.h"
#include "device/usb_audio_sink.h"
#include "device/usb_fallback.h"
#include "hal/audio.h"
#include "hal/clock.h"
#include "hal/display.h"
#include "hal/power.h"
#include "settings/settings.h"
#include "usb.h"

enum {
    HOST_TIMEOUT_MS = 3000,
    STREAM_IDLE_MS = 100,
    POLLS_PER_SERVICE = 4,
    BITS_PER_BYTE = 8,
    NOTICE_REFRESH_MS = 1000,
    REPORT_QUEUE_CAPACITY = 8
};

static UsbShared *shared;
static UsbPort port;
static UsbAudio audio;
static UsbAudioSink sink;
static UsbFallback fallback;
static uint32_t open_rate;
static uint32_t last_packet_ms;
static bool receiving;
static bool playing;
static uint32_t notice_refreshed_ms;
static uint32_t screen_timeout_ms;
static uint32_t screen_used_ms;
static bool screen_dark;
static AppDacStatus shown_status;
static bool shown_valid;
static uint8_t reports[REPORT_QUEUE_CAPACITY];
static uint8_t report_start;
static uint8_t report_count;

static void stop_output(void);

static void receive_stream(const uint8_t *bytes, uint32_t length)
{
    if (receiving) {
        last_packet_ms = hal_clock_milliseconds();
        usb_audio_sink_set_frame_mask(&sink, port.device.speed == USB_SPEED_HIGH
                                                 ? USB_AUDIO_SINK_FRAME_MASK_HS
                                                 : USB_AUDIO_SINK_FRAME_MASK_FS);
        usb_audio_sink_count_frame(&sink, port.packet_frame);
        usb_audio_sink_write(&sink, bytes, length, board_audio_stream_consumed());
    }
}

static void serve_usb(void)
{
    for (int poll = 0; poll < POLLS_PER_SERVICE; poll++) {
        usb_poll(&port);
    }
}

static void fall_back_to_full_speed(void)
{
    shared->high_speed_failed = true;
    shared->link.high_speed_allowed = false;
    port.link.high_speed_allowed = false;
    port.configured = false;
    port.in_busy = false;
    port.report_busy = false;
    port.setup_pending = false;
    port.control_out_pending = false;
    port.device.configuration = 0;
    usb_device_allow_high_speed(&port.device, false);
    usb_audio_reset(&audio);
    receiving = false;
    stop_output();
    usb_port_connect(&port);
}

static void current_status(AppDacStatus *status)
{
    uint8_t sample_bytes = usb_audio_sample_bytes(&audio);
    HalBattery battery = hal_power_battery();
    *status = (AppDacStatus){
        .sample_rate = audio.rate,
        .missed = sink.stats.missed,
        .dropped = sink.stats.dropped,
        .repeated = sink.stats.repeated,
        .restarts = sink.stats.realigned,
        .bits = (uint8_t)(BITS_PER_BYTE * sample_bytes),
        .volume = shared->dac_volume,
        .max_volume = HAL_AUDIO_VOLUME_MAX,
        .battery_percent = battery.percent,
        .state = sample_bytes == 0 ? APP_DAC_WAITING
                 : open_rate == 0  ? APP_DAC_FAILED
                 : playing         ? APP_DAC_PLAYING
                                   : APP_DAC_PAUSED,
        .high_speed = port.device.speed == USB_SPEED_HIGH,
        .battery_known = battery.known,
        .charging = battery.charging,
    };
}

static bool status_differs(const AppDacStatus *first, const AppDacStatus *second)
{
    return first->sample_rate != second->sample_rate || first->missed != second->missed ||
           first->dropped != second->dropped || first->repeated != second->repeated ||
           first->restarts != second->restarts || first->bits != second->bits ||
           first->volume != second->volume || first->max_volume != second->max_volume ||
           first->battery_percent != second->battery_percent || first->state != second->state ||
           first->high_speed != second->high_speed ||
           first->battery_known != second->battery_known || first->charging != second->charging;
}

static void show_state(void)
{
    current_status(&shown_status);
    shown_valid = true;
    notice_refreshed_ms = hal_clock_milliseconds();
    if (!screen_dark) {
        app_dac_show(&shown_status);
    }
}

static void refresh_state(void)
{
    uint32_t now_ms = hal_clock_milliseconds();
    if (now_ms - notice_refreshed_ms < NOTICE_REFRESH_MS) {
        return;
    }
    notice_refreshed_ms = now_ms;
    AppDacStatus status;
    current_status(&status);
    if (shown_valid) {
        AppDacStatus visible = shown_status;
        visible.missed = status.missed;
        visible.dropped = status.dropped;
        visible.repeated = status.repeated;
        visible.restarts = status.restarts;
        if (!status_differs(&visible, &status)) {
            shown_status = status;
            return;
        }
    }
    shown_status = status;
    shown_valid = true;
    if (!screen_dark) {
        app_dac_show(&shown_status);
    }
}

static void apply_attenuation(void)
{
    uint8_t player = board_audio_stream_attenuation();
    uint8_t host = usb_audio_attenuation(&audio);
    uint32_t total = player + (uint32_t)host;
    bool muted = player == USB_AUDIO_SINK_MUTED || host == USB_AUDIO_MUTED;
    usb_audio_sink_set_attenuation(
        &sink, muted || total >= USB_AUDIO_SINK_MUTED ? USB_AUDIO_SINK_MUTED : (uint8_t)total);
}

static void stop_output(void)
{
    if (playing) {
        board_audio_stream_pause();
        playing = false;
    }
    usb_audio_sink_start(&sink, audio.rate, usb_audio_sample_bytes(&audio));
}

static void follow_format(void)
{
    receiving = false;
    stop_output();
    if (usb_audio_sample_bytes(&audio) != 0 && audio.rate != open_rate) {
        open_rate = board_audio_stream_open(audio.rate, serve_usb) ? audio.rate : 0;
    }
    apply_attenuation();
    receiving = open_rate != 0 && usb_audio_sample_bytes(&audio) != 0;
    show_state();
}

static void follow_host(void)
{
    uint8_t changes = usb_audio_take_changes(&audio);
    if ((changes & USB_AUDIO_CHANGED_VOLUME) != 0) {
        apply_attenuation();
    }
    if ((changes & USB_AUDIO_CHANGED_FORMAT) != 0) {
        follow_format();
    }
}

static void keep_output(void)
{
    bool was_playing = playing;
    if (playing && hal_clock_milliseconds() - last_packet_ms > STREAM_IDLE_MS) {
        stop_output();
    } else if (!playing && receiving && usb_audio_sink_primed(&sink)) {
        playing = board_audio_stream_play();
        usb_audio_sink_set_playing(&sink, playing);
    }
    if (playing != was_playing) {
        show_state();
    }
}

static void step_volume(int step)
{
    int level = shared->dac_volume + step;
    if (level < 0 || level > HAL_AUDIO_VOLUME_MAX) {
        return;
    }
    shared->dac_volume = (uint8_t)level;
    hal_audio_set_volume(shared->dac_volume);
    apply_attenuation();
    show_state();
}

static void queue_report(uint8_t report)
{
    if (report_count + 2 > REPORT_QUEUE_CAPACITY) {
        return;
    }
    reports[(report_start + report_count++) % REPORT_QUEUE_CAPACITY] = report;
    reports[(report_start + report_count++) % REPORT_QUEUE_CAPACITY] = 0;
}

static void send_reports(void)
{
    if (report_count > 0 && usb_send_report(&port, reports[report_start])) {
        report_start = (uint8_t)((report_start + 1) % REPORT_QUEUE_CAPACITY);
        report_count--;
    }
}

static void light_screen(bool lit)
{
    screen_used_ms = hal_clock_milliseconds();
    if (screen_dark != lit) {
        return;
    }
    screen_dark = !lit;
    hal_display_set_power(lit);
    if (lit) {
        show_state();
    }
}

static void dim_when_idle(void)
{
    if (!screen_dark && screen_timeout_ms != 0 &&
        hal_clock_milliseconds() - screen_used_ms >= screen_timeout_ms) {
        light_screen(false);
    }
}

static bool user_left(void)
{
    for (;;) {
        AppDacKey key = app_dac_next_key();
        if (key == APP_DAC_KEY_SCREEN) {
            light_screen(screen_dark);
            continue;
        }
        if (key != APP_DAC_KEY_NONE) {
            light_screen(true);
        }
        switch (key) {
        case APP_DAC_KEY_NONE:
        case APP_DAC_KEY_SCREEN:
            return false;
        case APP_DAC_KEY_VOLUME_UP:
            step_volume(1);
            break;
        case APP_DAC_KEY_VOLUME_DOWN:
            step_volume(-1);
            break;
        case APP_DAC_KEY_PLAY_PAUSE:
            queue_report(USB_HID_PLAY_PAUSE);
            break;
        case APP_DAC_KEY_NEXT:
            queue_report(USB_HID_NEXT);
            break;
        case APP_DAC_KEY_PREVIOUS:
            queue_report(USB_HID_PREVIOUS);
            break;
        case APP_DAC_KEY_LEAVE:
            return true;
        }
    }
}

static void serve(void)
{
    screen_timeout_ms = app_dac_keys_start();
    screen_dark = false;
    screen_used_ms = hal_clock_milliseconds();
    while (usb_vbus_present() && !user_left()) {
        dim_when_idle();
        serve_usb();
        hal_audio_service();
        board_display_service();
        follow_host();
        keep_output();
        send_reports();
        refresh_state();
        if (usb_fallback_due(&fallback,
                             port.configured && (audio.host_active || audio.alt != 0 || receiving),
                             hal_clock_milliseconds())) {
            fall_back_to_full_speed();
        }
    }
    light_screen(true);
    app_dac_keys_stop();
}

static void start_session(void)
{
    uint32_t frames = 0;
    uint32_t *ring = board_audio_stream_ring(&frames);
    usb_audio_sink_init(&sink, ring, frames);
    open_rate = 0;
    receiving = false;
    playing = false;
    report_count = 0;
    shown_valid = false;
    port = (UsbPort){.link = shared->link,
                     .bulk_packet = USB_PACKET_SIZE,
                     .audio = &audio,
                     .receive_stream = receive_stream};
    usb_audio_init(&audio, &port.device);
    usb_device_allow_high_speed(&port.device, port.link.high_speed_allowed);
    if (!shared->dac_volume_known) {
        shared->dac_volume = (uint8_t)SETTINGS_DEFAULT_DAC_VOLUME;
    }
    hal_audio_set_volume(shared->dac_volume);
}

void usb_dac_session(UsbShared *state)
{
    shared = state;
    uint8_t level = board_audio_volume_level();
    start_session();
    show_state();
    uint8_t starting_volume = shared->dac_volume;
    if (usb_wait_for_host(&port, HOST_TIMEOUT_MS)) {
        show_state();
        usb_fallback_start(&fallback, port.link.high_speed_allowed, hal_clock_milliseconds());
        serve();
    }
    receiving = false;
    stop_output();
    board_audio_stream_close();
    hal_audio_set_volume(level);
    usb_power_down();
    if (shared->dac_volume != starting_volume) {
        app_remember_dac_volume(shared->dac_volume);
    }
}
