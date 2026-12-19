#include <stddef.h>

#include "check.h"
#include "device/usb_audio.h"

enum {
    CONFIGURATION_LENGTH = 262,
    REPORT_DESCRIPTOR_LENGTH = 29,
    HID_DESCRIPTOR_LENGTH = 9,
    AS_GENERAL_LENGTH = 16,
    FORMAT_LENGTH = 6,
    AC_CLASS_LENGTH = 64,
    RATE_COUNT_FS = 4,
    RATE_COUNT_HS = 6,
    STREAMING_INTERFACE_INDEX = 1
};

static const uint32_t RATES[RATE_COUNT_HS] = {44100, 48000, 88200, 96000, 176400, 192000};
static const uint16_t FS_PACKETS[4] = {0, USB_AUDIO_FS_PACKET_16, USB_AUDIO_FS_PACKET_24,
                                       USB_AUDIO_FS_PACKET_32};
static const uint16_t HS_PACKETS[4] = {0, USB_AUDIO_HS_PACKET_16, USB_AUDIO_HS_PACKET_24,
                                       USB_AUDIO_HS_PACKET_32};

static UsbDevice device;

static UsbSetup setup(uint8_t type, uint8_t request, uint16_t value, uint16_t index,
                      uint16_t length)
{
    return (UsbSetup){type, request, value, index, length};
}

static UsbAudio ready_audio_speed(UsbSpeed speed)
{
    UsbAudio audio;
    usb_audio_init(&audio, &device);
    usb_device_set_speed(&device, speed);
    return audio;
}

static UsbAudio ready_audio(void)
{
    return ready_audio_speed(USB_SPEED_FULL);
}

static UsbAudio high_speed_audio(void)
{
    return ready_audio_speed(USB_SPEED_HIGH);
}

static UsbReply configuration_at(UsbAudio *audio, uint8_t kind)
{
    return usb_audio_setup(audio, setup(0x80, 6, (uint16_t)(kind << 8), 0, 512));
}

static UsbReply configuration(UsbAudio *audio)
{
    return configuration_at(audio, 2);
}

static const uint8_t *find_interface(UsbReply reply, uint8_t number, uint8_t alt)
{
    for (uint16_t offset = 0; offset + 1 < reply.length; offset += reply.data[offset]) {
        const uint8_t *bytes = reply.data + offset;
        if (bytes[0] == 0) {
            break;
        }
        if (bytes[1] == 4 && bytes[2] == number && bytes[3] == alt) {
            return bytes;
        }
    }
    return NULL;
}

static const uint8_t *find_ac_descriptor(UsbReply reply, uint8_t subtype, int occurrence)
{
    uint32_t offset = 0;
    bool audio_control = false;
    while (offset + 1 < reply.length) {
        const uint8_t *bytes = reply.data + offset;
        if (bytes[0] == 0) {
            break;
        }
        if (bytes[1] == 4 && bytes[2] == 0) {
            audio_control = true;
        } else if (bytes[1] == 4) {
            audio_control = false;
        } else if (audio_control && bytes[1] == 0x24 && bytes[2] == subtype) {
            if (occurrence-- == 0) {
                return bytes;
            }
        }
        offset += bytes[0];
    }
    return NULL;
}

static const uint8_t *find_as_descriptor(UsbReply reply, uint8_t alt, uint8_t subtype)
{
    uint32_t offset = 0;
    bool streaming = false;
    while (offset + 1 < reply.length) {
        const uint8_t *bytes = reply.data + offset;
        if (bytes[0] == 0) {
            break;
        }
        if (bytes[1] == 4) {
            streaming = bytes[2] == STREAMING_INTERFACE_INDEX && bytes[3] == alt;
        } else if (streaming && bytes[1] == 0x24 && bytes[2] == subtype) {
            return bytes;
        }
        offset += bytes[0];
    }
    return NULL;
}

static const uint8_t *streaming_endpoint(UsbReply reply, int occurrence)
{
    uint32_t offset = 0;
    bool streaming = false;
    for (int found = 0; offset + 1 < reply.length; offset += reply.data[offset]) {
        const uint8_t *bytes = reply.data + offset;
        if (bytes[0] == 0) {
            break;
        }
        if (bytes[1] == 4) {
            streaming = bytes[2] == STREAMING_INTERFACE_INDEX && bytes[3] != 0;
        } else if (streaming && bytes[1] == 5) {
            if (found++ == occurrence) {
                return bytes;
            }
        }
    }
    return NULL;
}

static uint32_t rate_at(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

static uint32_t rate3_at(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16;
}

static uint16_t packet_at(const uint8_t *endpoint)
{
    return (uint16_t)(endpoint[4] | endpoint[5] << 8);
}

static void set_cur(UsbAudio *audio, UsbSetup request, const uint8_t *bytes, uint16_t length)
{
    CHECK_EQUAL(USB_REPLY_RECEIVE, usb_audio_setup(audio, request).kind);
    CHECK_EQUAL(USB_REPLY_STATUS, usb_audio_receive(audio, request, bytes, length).kind);
}

static void the_device_descriptor_announces_a_high_speed_uac2_composite(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = usb_audio_setup(&audio, setup(0x80, 6, 0x0100, 0, 64));
    CHECK_EQUAL(USB_REPLY_DATA, reply.kind);
    CHECK_EQUAL(18, reply.length);
    CHECK_EQUAL(0x00, reply.data[2]);
    CHECK_EQUAL(0x02, reply.data[3]);
    CHECK_EQUAL(0xEF, reply.data[4]);
    CHECK_EQUAL(0x02, reply.data[5]);
    CHECK_EQUAL(0x01, reply.data[6]);
    CHECK_EQUAL(USB_PACKET_SIZE, reply.data[7]);
    CHECK_EQUAL(0x02, reply.data[10]);
    CHECK_EQUAL(0x00, reply.data[11]);
    CHECK_EQUAL(0x02, reply.data[12]);
    CHECK_EQUAL(0x01, reply.data[13]);
    CHECK_EQUAL(0, reply.data[16]);
    CHECK_EQUAL(1, reply.data[17]);
}

static void the_configuration_walks_to_its_declared_length(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = configuration(&audio);
    CHECK_EQUAL(USB_REPLY_DATA, reply.kind);
    CHECK_EQUAL(CONFIGURATION_LENGTH, reply.length);
    CHECK_EQUAL(CONFIGURATION_LENGTH, reply.data[2] | reply.data[3] << 8);
    CHECK_EQUAL(3, reply.data[4]);
    CHECK_EQUAL(1, reply.data[5]);
    CHECK_EQUAL(0x80, reply.data[7]);
    uint16_t offset = 0;
    while (offset < reply.length && reply.data[offset] > 0) {
        offset += reply.data[offset];
    }
    CHECK_EQUAL(CONFIGURATION_LENGTH, offset);
}

static void the_audio_function_is_grouped_by_an_iad(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = configuration(&audio);
    const uint8_t *iad = reply.data + 9;
    CHECK_EQUAL(8, iad[0]);
    CHECK_EQUAL(0x0B, iad[1]);
    CHECK_EQUAL(0, iad[2]);
    CHECK_EQUAL(2, iad[3]);
    CHECK_EQUAL(0x01, iad[4]);
    CHECK_EQUAL(0x00, iad[5]);
    CHECK_EQUAL(0x20, iad[6]);
    const uint8_t *control = find_interface(reply, 0, 0);
    CHECK(control != NULL);
    CHECK_EQUAL(0, control[4]);
    CHECK_EQUAL(0x01, control[5]);
    CHECK_EQUAL(0x01, control[6]);
    CHECK_EQUAL(0x20, control[7]);
}

static void the_control_header_covers_its_units_and_clock(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = configuration(&audio);
    const uint8_t *header = find_ac_descriptor(reply, 0x01, 0);
    CHECK(header != NULL);
    CHECK_EQUAL(9, header[0]);
    CHECK_EQUAL(0x00, header[3]);
    CHECK_EQUAL(0x02, header[4]);
    CHECK_EQUAL(0x00, header[5]);
    uint16_t total = 0;
    for (const uint8_t *unit = header; unit[1] == 0x24; unit += unit[0]) {
        total += unit[0];
    }
    CHECK_EQUAL(AC_CLASS_LENGTH, header[6] | header[7] << 8);
    CHECK_EQUAL(header[6] | header[7] << 8, total);
    const uint8_t *clock = find_ac_descriptor(reply, 0x0A, 0);
    CHECK(clock != NULL);
    CHECK_EQUAL(8, clock[0]);
    CHECK_EQUAL(1, clock[3]);
    CHECK_EQUAL(0x03, clock[4]);
    CHECK_EQUAL(0x03, clock[5]);
    const uint8_t *input = find_ac_descriptor(reply, 0x02, 0);
    CHECK(input != NULL);
    CHECK_EQUAL(17, input[0]);
    CHECK_EQUAL(2, input[3]);
    CHECK_EQUAL(0x01, input[4]);
    CHECK_EQUAL(0x01, input[5]);
    CHECK_EQUAL(1, input[7]);
    CHECK_EQUAL(2, input[8]);
    CHECK_EQUAL(3, input[9]);
    CHECK_EQUAL(0, input[10]);
    CHECK_EQUAL(0, input[11]);
    CHECK_EQUAL(0, input[12]);
    const uint8_t *feature = find_ac_descriptor(reply, 0x06, 0);
    CHECK(feature != NULL);
    CHECK_EQUAL(18, feature[0]);
    CHECK_EQUAL(3, feature[3]);
    CHECK_EQUAL(2, feature[4]);
    CHECK_EQUAL(0x0F, feature[5]);
    CHECK_EQUAL(0, feature[6]);
    CHECK_EQUAL(0, feature[9]);
    CHECK_EQUAL(0, feature[13]);
    const uint8_t *output = find_ac_descriptor(reply, 0x03, 0);
    CHECK(output != NULL);
    CHECK_EQUAL(12, output[0]);
    CHECK_EQUAL(4, output[3]);
    CHECK_EQUAL(0x02, output[4]);
    CHECK_EQUAL(0x03, output[5]);
    CHECK_EQUAL(3, output[7]);
    CHECK_EQUAL(1, output[8]);
}

static void all_streaming_settings_offer_16_24_and_32_bit_pcm(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = configuration(&audio);
    static const uint8_t subslots[4] = {0, 2, 3, 4};
    static const uint8_t resolutions[4] = {0, 16, 24, 32};
    for (int alt = 1; alt <= 3; alt++) {
        const uint8_t *general = find_as_descriptor(reply, (uint8_t)alt, 0x01);
        CHECK(general != NULL);
        CHECK_EQUAL(AS_GENERAL_LENGTH, general[0]);
        CHECK_EQUAL(2, general[3]);
        CHECK_EQUAL(0, general[4]);
        CHECK_EQUAL(1, general[5]);
        CHECK_EQUAL(1, general[6]);
        CHECK_EQUAL(0, general[9]);
        CHECK_EQUAL(2, general[10]);
        CHECK_EQUAL(3, general[11]);
        CHECK_EQUAL(0, general[14]);
        const uint8_t *format = find_as_descriptor(reply, (uint8_t)alt, 0x02);
        CHECK(format != NULL);
        CHECK_EQUAL(FORMAT_LENGTH, format[0]);
        CHECK_EQUAL(1, format[3]);
        CHECK_EQUAL(subslots[alt], format[4]);
        CHECK_EQUAL(resolutions[alt], format[5]);
    }
}

static void each_streaming_endpoint_matches_its_format_and_speed(void)
{
    for (int speed_index = 0; speed_index < 2; speed_index++) {
        UsbSpeed speed = speed_index == 0 ? USB_SPEED_FULL : USB_SPEED_HIGH;
        UsbAudio audio = ready_audio_speed(speed);
        UsbReply reply = configuration(&audio);
        for (int alt = 1; alt <= 3; alt++) {
            const uint8_t *endpoint = streaming_endpoint(reply, alt - 1);
            CHECK(endpoint != NULL);
            CHECK_EQUAL(USB_AUDIO_ENDPOINT, endpoint[2]);
            CHECK_EQUAL(0x09, endpoint[3]);
            CHECK_EQUAL(1, endpoint[6]);
            uint16_t expected = speed == USB_SPEED_HIGH ? HS_PACKETS[alt] : FS_PACKETS[alt];
            CHECK_EQUAL(expected, packet_at(endpoint));
            CHECK_EQUAL(expected, usb_audio_endpoint_packet(&audio, (uint8_t)alt));
            const uint8_t *companion = endpoint + endpoint[0];
            CHECK_EQUAL(8, companion[0]);
            CHECK_EQUAL(0x25, companion[1]);
            CHECK_EQUAL(0x01, companion[2]);
            CHECK_EQUAL(0, companion[3]);
            CHECK_EQUAL(0, companion[4]);
        }
    }
}

static void every_offered_format_fits_its_advertised_packet(void)
{
    for (int speed_index = 0; speed_index < 2; speed_index++) {
        uint32_t factor = speed_index == 0 ? 1000 : 8000;
        int rate_count = speed_index == 0 ? RATE_COUNT_FS : RATE_COUNT_HS;
        for (uint32_t sample_bytes = 2; sample_bytes <= 4; sample_bytes++) {
            uint16_t packet =
                speed_index == 0 ? FS_PACKETS[sample_bytes - 1] : HS_PACKETS[sample_bytes - 1];
            CHECK(packet <= USB_AUDIO_MAX_PACKET);
            for (int index = 0; index < rate_count; index++) {
                uint32_t frames = (RATES[index] + factor - 1) / factor;
                CHECK(frames * 2 * sample_bytes <= packet);
            }
        }
    }
}

static void the_other_speed_configuration_follows_the_bus_speed(void)
{
    UsbAudio high = high_speed_audio();
    UsbReply hs_current = configuration_at(&high, 2);
    CHECK_EQUAL(2, hs_current.data[1]);
    CHECK_EQUAL(CONFIGURATION_LENGTH, hs_current.length);
    for (int alt = 1; alt <= 3; alt++) {
        const uint8_t *endpoint = streaming_endpoint(hs_current, alt - 1);
        CHECK(endpoint != NULL);
        CHECK_EQUAL(HS_PACKETS[alt], packet_at(endpoint));
    }
    const uint8_t *hid = find_interface(hs_current, USB_HID_INTERFACE, 0);
    CHECK(hid != NULL);
    CHECK_EQUAL(USB_HID_INTERVAL_HIGH_SPEED, hid[hid[0] + HID_DESCRIPTOR_LENGTH + 6]);
    UsbReply hs_other = configuration_at(&high, 7);
    CHECK_EQUAL(7, hs_other.data[1]);
    CHECK_EQUAL(CONFIGURATION_LENGTH, hs_other.length);
    for (int alt = 1; alt <= 3; alt++) {
        const uint8_t *endpoint = streaming_endpoint(hs_other, alt - 1);
        CHECK(endpoint != NULL);
        CHECK_EQUAL(FS_PACKETS[alt], packet_at(endpoint));
    }
    UsbAudio full = ready_audio();
    UsbReply fs_current = configuration(&full);
    for (int alt = 1; alt <= 3; alt++) {
        const uint8_t *endpoint = streaming_endpoint(fs_current, alt - 1);
        CHECK(endpoint != NULL);
        CHECK_EQUAL(FS_PACKETS[alt], packet_at(endpoint));
    }
    UsbReply fs_other = configuration_at(&full, 7);
    CHECK_EQUAL(7, fs_other.data[1]);
    for (int alt = 1; alt <= 3; alt++) {
        const uint8_t *endpoint = streaming_endpoint(fs_other, alt - 1);
        CHECK(endpoint != NULL);
        CHECK_EQUAL(HS_PACKETS[alt], packet_at(endpoint));
    }
}

static void a_high_speed_device_has_a_qualifier_that_full_speed_hides(void)
{
    UsbAudio high = high_speed_audio();
    UsbReply reply = usb_audio_setup(&high, setup(0x80, 6, 0x0600, 0, 10));
    CHECK_EQUAL(USB_REPLY_DATA, reply.kind);
    CHECK_EQUAL(10, reply.length);
    CHECK_EQUAL(6, reply.data[1]);
    CHECK_EQUAL(0x00, reply.data[2]);
    CHECK_EQUAL(0x02, reply.data[3]);
    CHECK_EQUAL(0xEF, reply.data[4]);
    CHECK_EQUAL(0x02, reply.data[5]);
    CHECK_EQUAL(0x01, reply.data[6]);
    CHECK_EQUAL(USB_PACKET_SIZE, reply.data[7]);
    CHECK_EQUAL(1, reply.data[8]);
    UsbAudio masked = ready_audio();
    usb_device_allow_high_speed(&device, false);
    CHECK_EQUAL(USB_REPLY_STALL, usb_audio_setup(&masked, setup(0x80, 6, 0x0600, 0, 10)).kind);
    CHECK_EQUAL(USB_REPLY_STALL, usb_audio_setup(&masked, setup(0x80, 6, 0x0700, 0, 512)).kind);
}

static void choosing_a_streaming_setting_reports_the_sample_size(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = usb_audio_setup(&audio, setup(0x01, 11, 1, 1, 0));
    CHECK_EQUAL(USB_ACTION_STREAM, reply.action);
    CHECK_EQUAL(1, reply.value);
    CHECK_EQUAL(2, usb_audio_sample_bytes(&audio));
    CHECK_EQUAL(USB_AUDIO_CHANGED_FORMAT, usb_audio_take_changes(&audio));
    CHECK_EQUAL(0, usb_audio_take_changes(&audio));
    usb_audio_setup(&audio, setup(0x01, 11, 2, 1, 0));
    CHECK_EQUAL(3, usb_audio_sample_bytes(&audio));
    usb_audio_setup(&audio, setup(0x01, 11, 3, 1, 0));
    CHECK_EQUAL(4, usb_audio_sample_bytes(&audio));
    reply = usb_audio_setup(&audio, setup(0x81, 10, 0, 1, 1));
    CHECK_EQUAL(1, reply.length);
    CHECK_EQUAL(3, reply.data[0]);
    usb_audio_setup(&audio, setup(0x01, 11, 0, 1, 0));
    CHECK_EQUAL(0, usb_audio_sample_bytes(&audio));
}

static void unknown_settings_stall(void)
{
    UsbAudio audio = ready_audio();
    CHECK_EQUAL(USB_REPLY_STALL, usb_audio_setup(&audio, setup(0x01, 11, 4, 1, 0)).kind);
    CHECK_EQUAL(USB_REPLY_STALL, usb_audio_setup(&audio, setup(0x01, 11, 1, 0, 0)).kind);
    CHECK_EQUAL(USB_REPLY_STATUS, usb_audio_setup(&audio, setup(0x01, 11, 0, 0, 0)).kind);
}

static void a_bus_reset_or_new_configuration_stops_streaming(void)
{
    UsbAudio audio = ready_audio();
    usb_audio_setup(&audio, setup(0x01, 11, 1, 1, 0));
    usb_audio_reset(&audio);
    CHECK_EQUAL(0, usb_audio_sample_bytes(&audio));
    usb_audio_setup(&audio, setup(0x01, 11, 1, 1, 0));
    UsbReply reply = usb_audio_setup(&audio, setup(0x00, 9, 1, 0, 0));
    CHECK_EQUAL(USB_ACTION_CONFIGURE, reply.action);
    CHECK_EQUAL(0, usb_audio_sample_bytes(&audio));
}

static void the_clock_source_reports_supported_rates_for_each_speed(void)
{
    UsbAudio full = ready_audio();
    UsbReply count_reply = usb_audio_setup(&full, setup(0xA1, 0x02, 0x0100, 0x0100, 2));
    CHECK_EQUAL(USB_REPLY_DATA, count_reply.kind);
    CHECK_EQUAL(2, count_reply.length);
    CHECK_EQUAL(RATE_COUNT_FS, count_reply.data[0] | count_reply.data[1] << 8);
    UsbReply full_range = usb_audio_setup(&full, setup(0xA1, 0x02, 0x0100, 0x0100, 255));
    CHECK_EQUAL(USB_REPLY_DATA, full_range.kind);
    CHECK_EQUAL(2 + 12 * RATE_COUNT_FS, full_range.length);
    for (int index = 0; index < RATE_COUNT_FS; index++) {
        const uint8_t *triplet = full_range.data + 2 + 12 * index;
        CHECK_EQUAL(RATES[index], rate_at(triplet));
        CHECK_EQUAL(RATES[index], rate_at(triplet + 4));
        CHECK_EQUAL(0, rate_at(triplet + 8));
    }
    UsbAudio high = high_speed_audio();
    UsbReply high_count = usb_audio_setup(&high, setup(0xA1, 0x02, 0x0100, 0x0100, 2));
    CHECK_EQUAL(RATE_COUNT_HS, high_count.data[0] | high_count.data[1] << 8);
    UsbReply high_range = usb_audio_setup(&high, setup(0xA1, 0x02, 0x0100, 0x0100, 255));
    CHECK_EQUAL(USB_REPLY_DATA, high_range.kind);
    CHECK_EQUAL(2 + 12 * RATE_COUNT_HS, high_range.length);
    for (int index = 0; index < RATE_COUNT_HS; index++) {
        const uint8_t *triplet = high_range.data + 2 + 12 * index;
        CHECK_EQUAL(RATES[index], rate_at(triplet));
        CHECK_EQUAL(RATES[index], rate_at(triplet + 4));
        CHECK_EQUAL(0, rate_at(triplet + 8));
    }
}

static void the_host_sets_and_reads_uac2_sample_rates(void)
{
    UsbAudio audio = high_speed_audio();
    CHECK_EQUAL(48000, audio.rate);
    UsbReply current = usb_audio_setup(&audio, setup(0xA1, 0x01, 0x0100, 0x0100, 4));
    CHECK_EQUAL(4, current.length);
    CHECK_EQUAL(48000, rate_at(current.data));
    static const uint8_t rates[][4] = {{0x88, 0x58, 0x01, 0x00},
                                       {0x00, 0x77, 0x01, 0x00},
                                       {0x10, 0xB1, 0x02, 0x00},
                                       {0x00, 0xEE, 0x02, 0x00}};
    static const uint32_t values[4] = {88200, 96000, 176400, 192000};
    for (size_t index = 0; index < 4; index++) {
        UsbSetup request = setup(0x21, 0x01, 0x0100, 0x0100, 4);
        set_cur(&audio, request, rates[index], 4);
        CHECK_EQUAL(values[index], audio.rate);
        CHECK_EQUAL(USB_AUDIO_CHANGED_FORMAT, usb_audio_take_changes(&audio));
        UsbReply reply = usb_audio_setup(&audio, setup(0xA1, 0x01, 0x0100, 0x0100, 4));
        CHECK_EQUAL(4, reply.length);
        CHECK_EQUAL(values[index], rate_at(reply.data));
    }
    CHECK(audio.host_active);
}

static void full_speed_hosts_stall_rates_above_ninety_six_kilohertz(void)
{
    UsbAudio audio = ready_audio();
    static const uint8_t high_rates[][4] = {{0x10, 0xB1, 0x02, 0x00}, {0x00, 0xEE, 0x02, 0x00}};
    for (size_t index = 0; index < 2; index++) {
        UsbReply reply =
            usb_audio_receive(&audio, setup(0x21, 0x01, 0x0100, 0x0100, 4), high_rates[index], 4);
        CHECK_EQUAL(USB_REPLY_STALL, reply.kind);
        CHECK_EQUAL(48000, audio.rate);
    }
    static const uint8_t rates[][4] = {{0x88, 0x58, 0x01, 0x00}, {0x00, 0x77, 0x01, 0x00}};
    static const uint32_t values[2] = {88200, 96000};
    for (size_t index = 0; index < 2; index++) {
        UsbSetup request = setup(0x21, 0x01, 0x0100, 0x0100, 4);
        set_cur(&audio, request, rates[index], 4);
        CHECK_EQUAL(values[index], audio.rate);
    }
}

static void legacy_endpoint_rate_controls_are_still_answered(void)
{
    UsbAudio audio = ready_audio();
    static const uint8_t rate[] = {0x44, 0xAC, 0x00};
    UsbSetup request = setup(0x22, 0x01, 0x0100, 0x01, 3);
    set_cur(&audio, request, rate, 3);
    CHECK_EQUAL(44100, audio.rate);
    CHECK_EQUAL(USB_AUDIO_CHANGED_FORMAT, usb_audio_take_changes(&audio));
    UsbReply reply = usb_audio_setup(&audio, setup(0xA2, 0x81, 0x0100, 0x01, 3));
    CHECK_EQUAL(3, reply.length);
    CHECK_EQUAL(44100, rate3_at(reply.data));
}

static void the_feature_unit_offers_uac2_volume_and_mute_controls(void)
{
    UsbAudio audio = ready_audio();
    UsbReply range = usb_audio_setup(&audio, setup(0xA1, 0x02, 0x0200, 0x0300, 8));
    CHECK_EQUAL(USB_REPLY_DATA, range.kind);
    CHECK_EQUAL(8, range.length);
    CHECK_EQUAL(1, range.data[0] | range.data[1] << 8);
    CHECK_EQUAL(0x00, range.data[2]);
    CHECK_EQUAL(0xC0, range.data[3]);
    CHECK_EQUAL(0x00, range.data[4]);
    CHECK_EQUAL(0x00, range.data[5]);
    CHECK_EQUAL(0x80, range.data[6]);
    CHECK_EQUAL(0x00, range.data[7]);
    UsbReply current = usb_audio_setup(&audio, setup(0xA1, 0x01, 0x0200, 0x0300, 2));
    CHECK_EQUAL(2, current.length);
    CHECK_EQUAL(0, current.data[0] | current.data[1] << 8);
    static const uint8_t minus_ten_db[] = {0x00, 0xF6};
    set_cur(&audio, setup(0x21, 0x01, 0x0200, 0x0300, 2), minus_ten_db, 2);
    CHECK_EQUAL(20, usb_audio_attenuation(&audio));
    CHECK_EQUAL(USB_AUDIO_CHANGED_VOLUME, usb_audio_take_changes(&audio));
    UsbReply after = usb_audio_setup(&audio, setup(0xA1, 0x01, 0x0200, 0x0300, 2));
    CHECK_EQUAL(0x00, after.data[0]);
    CHECK_EQUAL(0xF6, after.data[1]);
    static const uint8_t silent[] = {0x00, 0x80};
    set_cur(&audio, setup(0x21, 0x01, 0x0200, 0x0300, 2), silent, 2);
    CHECK_EQUAL(128, usb_audio_attenuation(&audio));
    UsbReply mute_range = usb_audio_setup(&audio, setup(0xA1, 0x02, 0x0100, 0x0300, 5));
    CHECK_EQUAL(USB_REPLY_DATA, mute_range.kind);
    CHECK_EQUAL(5, mute_range.length);
    CHECK_EQUAL(1, mute_range.data[0] | mute_range.data[1] << 8);
    CHECK_EQUAL(0, mute_range.data[2]);
    CHECK_EQUAL(1, mute_range.data[3]);
    CHECK_EQUAL(1, mute_range.data[4]);
    static const uint8_t on[] = {1};
    set_cur(&audio, setup(0x21, 0x01, 0x0100, 0x0300, 1), on, 1);
    CHECK_EQUAL(USB_AUDIO_MUTED, usb_audio_attenuation(&audio));
    UsbReply mute = usb_audio_setup(&audio, setup(0xA1, 0x01, 0x0100, 0x0300, 1));
    CHECK_EQUAL(1, mute.length);
    CHECK_EQUAL(1, mute.data[0]);
}

static void legacy_volume_range_requests_are_still_answered(void)
{
    UsbAudio audio = ready_audio();
    UsbReply minimum = usb_audio_setup(&audio, setup(0xA1, 0x82, 0x0200, 0x0300, 2));
    CHECK_EQUAL(0x00, minimum.data[0]);
    CHECK_EQUAL(0xC0, minimum.data[1]);
    UsbReply resolution = usb_audio_setup(&audio, setup(0xA1, 0x84, 0x0200, 0x0300, 2));
    CHECK_EQUAL(0x80, resolution.data[0]);
    UsbReply maximum = usb_audio_setup(&audio, setup(0xA1, 0x83, 0x0200, 0x0300, 2));
    CHECK_EQUAL(0, maximum.data[0] | maximum.data[1]);
}

static void requests_for_other_units_or_channels_stall(void)
{
    UsbAudio audio = ready_audio();
    CHECK_EQUAL(USB_REPLY_STALL,
                usb_audio_setup(&audio, setup(0xA1, 0x01, 0x0201, 0x0300, 2)).kind);
    CHECK_EQUAL(USB_REPLY_STALL,
                usb_audio_setup(&audio, setup(0x21, 0x01, 0x0200, 0x0500, 2)).kind);
    CHECK_EQUAL(USB_REPLY_STALL, usb_audio_setup(&audio, setup(0xA1, 0xFE, 0, 0, 1)).kind);
    CHECK_EQUAL(USB_REPLY_STALL,
                usb_audio_setup(&audio, setup(0x21, 0x01, 0x0100, 0x0100, 0)).kind);
}

static void the_configuration_ends_with_a_hid_interface_on_an_interrupt_endpoint(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = configuration(&audio);
    const uint8_t *interface = find_interface(reply, USB_HID_INTERFACE, 0);
    CHECK(interface != NULL);
    CHECK_EQUAL(USB_HID_INTERFACE, interface[2]);
    CHECK_EQUAL(1, interface[4]);
    CHECK_EQUAL(3, interface[5]);
    const uint8_t *hid = interface + interface[0];
    CHECK_EQUAL(HID_DESCRIPTOR_LENGTH, hid[0]);
    CHECK_EQUAL(0x21, hid[1]);
    CHECK_EQUAL(0x22, hid[6]);
    CHECK_EQUAL(REPORT_DESCRIPTOR_LENGTH, hid[7] | hid[8] << 8);
    const uint8_t *endpoint = hid + hid[0];
    CHECK_EQUAL(7, endpoint[0]);
    CHECK_EQUAL(5, endpoint[1]);
    CHECK_EQUAL(USB_HID_ENDPOINT, endpoint[2]);
    CHECK_EQUAL(3, endpoint[3]);
    CHECK_EQUAL(USB_HID_PACKET_SIZE, endpoint[4] | endpoint[5] << 8);
    CHECK_EQUAL(USB_HID_INTERVAL_MS, endpoint[6]);
    CHECK_EQUAL(reply.length, (uint16_t)(endpoint + endpoint[0] - reply.data));
}

static bool has_usage(UsbReply reply, uint8_t usage)
{
    for (uint16_t offset = 0; offset + 1 < reply.length; offset++) {
        if (reply.data[offset] == 0x09 && reply.data[offset + 1] == usage) {
            return true;
        }
    }
    return false;
}

static void the_report_descriptor_is_a_consumer_control_with_three_media_keys(void)
{
    UsbAudio audio = ready_audio();
    UsbReply reply = usb_audio_setup(&audio, setup(0x81, 6, 0x2200, USB_HID_INTERFACE, 255));
    CHECK_EQUAL(USB_REPLY_DATA, reply.kind);
    CHECK_EQUAL(REPORT_DESCRIPTOR_LENGTH, reply.length);
    CHECK_EQUAL(0x05, reply.data[0]);
    CHECK_EQUAL(0x0C, reply.data[1]);
    CHECK(has_usage(reply, 0xCD));
    CHECK(has_usage(reply, 0xB5));
    CHECK(has_usage(reply, 0xB6));
    CHECK_EQUAL(0xC0, reply.data[reply.length - 1]);
    UsbReply hid = usb_audio_setup(&audio, setup(0x81, 6, 0x2100, USB_HID_INTERFACE, 9));
    CHECK_EQUAL(9, hid.length);
    CHECK_EQUAL(0x21, hid.data[1]);
    CHECK_EQUAL(
        USB_REPLY_STALL,
        usb_audio_setup(&audio, setup(0x81, 6, 0x2200, STREAMING_INTERFACE_INDEX, 255)).kind);
}

static void hid_class_requests_are_answered(void)
{
    UsbAudio audio = ready_audio();
    CHECK_EQUAL(USB_REPLY_STATUS,
                usb_audio_setup(&audio, setup(0x21, 0x0A, 0, USB_HID_INTERFACE, 0)).kind);
    CHECK_EQUAL(USB_REPLY_STATUS,
                usb_audio_setup(&audio, setup(0x21, 0x0B, 1, USB_HID_INTERFACE, 0)).kind);
    CHECK_EQUAL(USB_REPLY_STALL,
                usb_audio_setup(&audio, setup(0x21, 0x09, 0x0100, USB_HID_INTERFACE, 1)).kind);
    usb_audio_set_report(&audio, USB_HID_NEXT);
    UsbReply report = usb_audio_setup(&audio, setup(0xA1, 0x01, 0x0100, USB_HID_INTERFACE, 1));
    CHECK_EQUAL(USB_REPLY_DATA, report.kind);
    CHECK_EQUAL(1, report.length);
    CHECK_EQUAL(USB_HID_NEXT, report.data[0]);
    UsbReply protocol = usb_audio_setup(&audio, setup(0xA1, 0x03, 0, USB_HID_INTERFACE, 1));
    CHECK_EQUAL(1, protocol.data[0]);
    UsbReply idle = usb_audio_setup(&audio, setup(0xA1, 0x02, 0, USB_HID_INTERFACE, 1));
    CHECK_EQUAL(0, idle.data[0]);
    CHECK_EQUAL(USB_REPLY_STATUS,
                usb_audio_setup(&audio, setup(0x01, 11, 0, USB_HID_INTERFACE, 0)).kind);
    CHECK_EQUAL(USB_REPLY_STALL,
                usb_audio_setup(&audio, setup(0x01, 11, 1, USB_HID_INTERFACE, 0)).kind);
}

static void standard_requests_reach_the_usb_device(void)
{
    UsbAudio audio = ready_audio();
    UsbReply address = usb_audio_setup(&audio, setup(0x00, 5, 7, 0, 0));
    CHECK_EQUAL(USB_ACTION_SET_ADDRESS, address.action);
    CHECK_EQUAL(7, address.value);
    CHECK_EQUAL(USB_REPLY_DATA, usb_audio_setup(&audio, setup(0x80, 6, 0x0302, 0, 64)).kind);
    CHECK_EQUAL(USB_REPLY_STALL, usb_audio_setup(&audio, setup(0x80, 6, 0x0304, 0, 64)).kind);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_device_descriptor_announces_a_high_speed_uac2_composite),
        TEST_CASE(the_configuration_walks_to_its_declared_length),
        TEST_CASE(the_audio_function_is_grouped_by_an_iad),
        TEST_CASE(the_control_header_covers_its_units_and_clock),
        TEST_CASE(all_streaming_settings_offer_16_24_and_32_bit_pcm),
        TEST_CASE(each_streaming_endpoint_matches_its_format_and_speed),
        TEST_CASE(every_offered_format_fits_its_advertised_packet),
        TEST_CASE(the_other_speed_configuration_follows_the_bus_speed),
        TEST_CASE(a_high_speed_device_has_a_qualifier_that_full_speed_hides),
        TEST_CASE(choosing_a_streaming_setting_reports_the_sample_size),
        TEST_CASE(unknown_settings_stall),
        TEST_CASE(a_bus_reset_or_new_configuration_stops_streaming),
        TEST_CASE(the_clock_source_reports_supported_rates_for_each_speed),
        TEST_CASE(the_host_sets_and_reads_uac2_sample_rates),
        TEST_CASE(full_speed_hosts_stall_rates_above_ninety_six_kilohertz),
        TEST_CASE(legacy_endpoint_rate_controls_are_still_answered),
        TEST_CASE(the_feature_unit_offers_uac2_volume_and_mute_controls),
        TEST_CASE(legacy_volume_range_requests_are_still_answered),
        TEST_CASE(requests_for_other_units_or_channels_stall),
        TEST_CASE(the_configuration_ends_with_a_hid_interface_on_an_interrupt_endpoint),
        TEST_CASE(the_report_descriptor_is_a_consumer_control_with_three_media_keys),
        TEST_CASE(hid_class_requests_are_answered),
        TEST_CASE(standard_requests_reach_the_usb_device),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
