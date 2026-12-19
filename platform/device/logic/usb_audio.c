#include "device/usb_audio.h"

#include <stddef.h>

enum {
    TYPE_STANDARD_DEVICE_IN = 0x80,
    TYPE_STANDARD_INTERFACE_IN = 0x81,
    TYPE_STANDARD_INTERFACE_OUT = 0x01,
    TYPE_CLASS_INTERFACE_OUT = 0x21,
    TYPE_CLASS_ENDPOINT_OUT = 0x22,
    TYPE_CLASS_INTERFACE_IN = 0xA1,
    TYPE_CLASS_ENDPOINT_IN = 0xA2,
    RECIPIENT_MASK = 0x1F,
    RECIPIENT_INTERFACE = 1,
    RECIPIENT_ENDPOINT = 2,
    REQUEST_GET_DESCRIPTOR = 6,
    REQUEST_GET_INTERFACE = 10,
    REQUEST_SET_INTERFACE = 11,
    REQUEST_SET_CUR = 0x01,
    REQUEST_GET_CUR = 0x81,
    REQUEST_GET_MIN = 0x82,
    REQUEST_GET_MAX = 0x83,
    REQUEST_GET_RES = 0x84,
    REQUEST_UAC2_CUR = 0x01,
    REQUEST_UAC2_RANGE = 0x02,
    REQUEST_HID_GET_REPORT = 0x01,
    REQUEST_HID_GET_IDLE = 0x02,
    REQUEST_HID_GET_PROTOCOL = 0x03,
    REQUEST_HID_SET_IDLE = 0x0A,
    REQUEST_HID_SET_PROTOCOL = 0x0B,
    DESCRIPTOR_DEVICE = 1,
    DESCRIPTOR_CONFIGURATION = 2,
    DESCRIPTOR_DEVICE_QUALIFIER = 6,
    DESCRIPTOR_OTHER_SPEED_CONFIGURATION = 7,
    DESCRIPTOR_INTERFACE = 4,
    DESCRIPTOR_ENDPOINT = 5,
    DESCRIPTOR_HID = 0x21,
    DESCRIPTOR_HID_REPORT = 0x22,
    HID_DESCRIPTOR_LENGTH = 9,
    HID_REPORT_PROTOCOL = 1,
    CONFIGURATION_TYPE_OFFSET = 1,
    AC_INTERFACE = 0,
    STREAMING_INTERFACE = 1,
    CLOCK_ENTITY = 1,
    FEATURE_ENTITY = 3,
    CLOCK_FREQUENCY_SELECTOR = 1,
    CLOCK_VALID_SELECTOR = 2,
    FEATURE_MUTE_SELECTOR = 1,
    FEATURE_VOLUME_SELECTOR = 2,
    LAST_ALT = USB_AUDIO_ALT_MAX,
    VOLUME_MIN = -16384,
    VOLUME_MAX = 0,
    VOLUME_RESOLUTION = 128,
    RATE_BYTES_LEGACY = 3,
    RATE_BYTES = 4,
    FS_RATE_COUNT = 4,
    INTERFACE_DESCRIPTOR_SIZE = 9,
    ENDPOINT_DESCRIPTOR_SIZE = 7
};

typedef enum AudioControl {
    CONTROL_NONE,
    CONTROL_MUTE,
    CONTROL_VOLUME,
    CONTROL_RATE,
    CONTROL_CLOCK_VALID
} AudioControl;

static const uint32_t RATES[] = {44100, 48000, 88200, 96000, 176400, 192000};

static const uint8_t DEVICE_DESCRIPTOR[] = {
    18,   1,    0x00, 0x02, 0xEF, 0x02, 0x01, USB_PACKET_SIZE, 0x09, 0x12, 0x02,
    0x00, 0x02, 0x01, 1,    2,    0,    1,
};

static const uint8_t DEVICE_QUALIFIER[] = {10, 6, 0x00, 0x02, 0xEF, 0x02, 0x01, USB_PACKET_SIZE,
                                           1,  0};

static const uint8_t REPORT_DESCRIPTOR[] = {
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x15, 0x00, 0x25, 0x01, 0x09, 0xCD, 0x09, 0xB5, 0x09,
    0xB6, 0x75, 0x01, 0x95, 0x03, 0x81, 0x02, 0x75, 0x05, 0x95, 0x01, 0x81, 0x03, 0xC0};

static const uint8_t HID_DESCRIPTOR[] = {
    HID_DESCRIPTOR_LENGTH, DESCRIPTOR_HID,           0x11, 0x01, 0, 1,
    DESCRIPTOR_HID_REPORT, sizeof REPORT_DESCRIPTOR, 0};

static const uint8_t CONFIGURATION_DESCRIPTOR[] = {
    0x09, 0x02, 0x06, 0x01, 0x03, 0x01, 0x00, 0x80, 0x32, 0x08, 0x0B, 0x00, 0x02, 0x01, 0x00, 0x20,
    0x00, 0x09, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x20, 0x00, 0x09, 0x24, 0x01, 0x00, 0x02, 0x00,
    0x40, 0x00, 0x00, 0x08, 0x24, 0x0A, 0x01, 0x03, 0x03, 0x00, 0x00, 0x11, 0x24, 0x02, 0x02, 0x01,
    0x01, 0x00, 0x01, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x24, 0x06, 0x03,
    0x02, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x24,
    0x03, 0x04, 0x02, 0x03, 0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x09, 0x04, 0x01, 0x00, 0x00, 0x01,
    0x02, 0x20, 0x00, 0x09, 0x04, 0x01, 0x01, 0x01, 0x01, 0x02, 0x20, 0x00, 0x10, 0x24, 0x01, 0x02,
    0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x06, 0x24, 0x02, 0x01,
    0x02, 0x10, 0x07, 0x05, 0x01, 0x09, 0x00, 0x00, 0x01, 0x08, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x09, 0x04, 0x01, 0x02, 0x01, 0x01, 0x02, 0x20, 0x00, 0x10, 0x24, 0x01, 0x02, 0x00, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x06, 0x24, 0x02, 0x01, 0x03, 0x18,
    0x07, 0x05, 0x01, 0x09, 0x00, 0x00, 0x01, 0x08, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09,
    0x04, 0x01, 0x03, 0x01, 0x01, 0x02, 0x20, 0x00, 0x10, 0x24, 0x01, 0x02, 0x00, 0x01, 0x01, 0x00,
    0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x06, 0x24, 0x02, 0x01, 0x04, 0x20, 0x07, 0x05,
    0x01, 0x09, 0x00, 0x00, 0x01, 0x08, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0x04, 0x02,
    0x00, 0x01, 0x03, 0x00, 0x00, 0x00, 0x09, 0x21, 0x11, 0x01, 0x00, 0x01, 0x22, 0x1D, 0x00, 0x07,
    0x05, 0x82, 0x03, 0x08, 0x00, 0x0A,
};

static const uint8_t RATE_RANGE_FS[] = {
    0x04, 0x00, 0x44, 0xAC, 0x00, 0x00, 0x44, 0xAC, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x80, 0xBB, 0x00, 0x00, 0x80, 0xBB, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x88, 0x58, 0x01, 0x00, 0x88, 0x58, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x77, 0x01, 0x00, 0x00, 0x77, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t RATE_RANGE_HS[] = {
    0x06, 0x00, 0x44, 0xAC, 0x00, 0x00, 0x44, 0xAC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0xBB, 0x00, 0x00, 0x80, 0xBB, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x88, 0x58, 0x01, 0x00,
    0x88, 0x58, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x77, 0x01, 0x00, 0x00, 0x77, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0xB1, 0x02, 0x00, 0x10, 0xB1, 0x02, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xEE, 0x02, 0x00, 0x00, 0xEE, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t VOLUME_RANGE[] = {1, 0, 0x00, 0xC0, 0x00, 0x00, 0x80, 0x00};
static const uint8_t MUTE_RANGE[] = {1, 0, 0, 1, 1};

_Static_assert(sizeof CONFIGURATION_DESCRIPTOR == USB_AUDIO_CONFIGURATION_LENGTH,
               "the UAC2 configuration is 262 bytes");
_Static_assert(sizeof DEVICE_DESCRIPTOR == 18, "the device descriptor is 18 bytes");
_Static_assert(sizeof DEVICE_QUALIFIER == 10, "the device qualifier is 10 bytes");

static uint16_t packet_for(uint8_t alt, UsbSpeed speed)
{
    static const uint16_t FULL[] = {0, USB_AUDIO_FS_PACKET_16, USB_AUDIO_FS_PACKET_24,
                                    USB_AUDIO_FS_PACKET_32};
    static const uint16_t HIGH[] = {0, USB_AUDIO_HS_PACKET_16, USB_AUDIO_HS_PACKET_24,
                                    USB_AUDIO_HS_PACKET_32};
    if (alt == 0 || alt > USB_AUDIO_ALT_MAX) {
        return 0;
    }
    return speed == USB_SPEED_HIGH ? HIGH[alt] : FULL[alt];
}

uint16_t usb_audio_endpoint_packet(const UsbAudio *audio, uint8_t alt)
{
    return packet_for(alt, audio->device->speed);
}

void usb_audio_init(UsbAudio *audio, UsbDevice *device)
{
    usb_device_init(device, "", 1);
    usb_device_allow_high_speed(device, true);
    *audio = (UsbAudio){.device = device, .rate = USB_AUDIO_DEFAULT_RATE};
}

static void set_alt(UsbAudio *audio, uint8_t alt)
{
    if (audio->alt != alt) {
        audio->alt = alt;
        audio->changes |= USB_AUDIO_CHANGED_FORMAT;
    }
}

void usb_audio_reset(UsbAudio *audio)
{
    set_alt(audio, 0);
    audio->host_active = false;
}

static UsbReply stall(void)
{
    return (UsbReply){USB_REPLY_STALL, NULL, 0, USB_ACTION_NONE, 0};
}

static UsbReply status(UsbAction action, uint16_t value)
{
    return (UsbReply){USB_REPLY_STATUS, NULL, 0, action, value};
}

static UsbReply data_reply(const uint8_t *bytes, uint16_t length, UsbSetup setup)
{
    uint16_t sent = length < setup.length ? length : setup.length;
    return (UsbReply){USB_REPLY_DATA, bytes, sent, USB_ACTION_NONE, 0};
}

static UsbReply little_endian(UsbAudio *audio, uint32_t value, uint16_t length, UsbSetup setup)
{
    for (uint16_t index = 0; index < length; index++) {
        audio->reply[index] = (uint8_t)(value >> (8 * index));
    }
    return data_reply(audio->reply, length, setup);
}

static bool rate_supported(const UsbAudio *audio, uint32_t rate)
{
    size_t count =
        audio->device->speed == USB_SPEED_HIGH ? sizeof RATES / sizeof RATES[0] : FS_RATE_COUNT;
    for (size_t index = 0; index < count; index++) {
        if (RATES[index] == rate) {
            return true;
        }
    }
    return false;
}

static bool rate_is_legacy(UsbSetup setup)
{
    return (setup.request_type & RECIPIENT_MASK) == RECIPIENT_ENDPOINT;
}

static AudioControl control_of(UsbSetup setup)
{
    uint8_t recipient = setup.request_type & RECIPIENT_MASK;
    uint8_t selector = (uint8_t)(setup.value >> 8);
    uint8_t channel = (uint8_t)(setup.value & 0xFF);
    if (channel != 0) {
        return CONTROL_NONE;
    }
    if (recipient == RECIPIENT_ENDPOINT) {
        bool rate =
            (setup.index & 0xFF) == USB_AUDIO_ENDPOINT && selector == CLOCK_FREQUENCY_SELECTOR;
        return rate ? CONTROL_RATE : CONTROL_NONE;
    }
    if (recipient != RECIPIENT_INTERFACE || (setup.index & 0xFF) != AC_INTERFACE) {
        return CONTROL_NONE;
    }
    uint8_t entity = (uint8_t)(setup.index >> 8);
    if (entity == CLOCK_ENTITY) {
        return selector == CLOCK_FREQUENCY_SELECTOR ? CONTROL_RATE
               : selector == CLOCK_VALID_SELECTOR   ? CONTROL_CLOCK_VALID
                                                    : CONTROL_NONE;
    }
    if (entity != FEATURE_ENTITY) {
        return CONTROL_NONE;
    }
    return selector == FEATURE_MUTE_SELECTOR     ? CONTROL_MUTE
           : selector == FEATURE_VOLUME_SELECTOR ? CONTROL_VOLUME
                                                 : CONTROL_NONE;
}

static UsbReply rate_range(const UsbAudio *audio, UsbSetup setup)
{
    if (audio->device->speed == USB_SPEED_HIGH) {
        return data_reply(RATE_RANGE_HS, sizeof RATE_RANGE_HS, setup);
    }
    return data_reply(RATE_RANGE_FS, sizeof RATE_RANGE_FS, setup);
}

static UsbReply class_in(UsbAudio *audio, UsbSetup setup)
{
    AudioControl control = control_of(setup);
    if (control == CONTROL_NONE) {
        return stall();
    }
    if (setup.request == REQUEST_UAC2_RANGE) {
        audio->host_active = true;
        if (control == CONTROL_RATE) {
            return rate_range(audio, setup);
        }
        if (control == CONTROL_VOLUME) {
            return data_reply(VOLUME_RANGE, sizeof VOLUME_RANGE, setup);
        }
        if (control == CONTROL_MUTE) {
            return data_reply(MUTE_RANGE, sizeof MUTE_RANGE, setup);
        }
        return stall();
    }
    if (setup.request == REQUEST_UAC2_CUR || setup.request == REQUEST_GET_CUR) {
        audio->host_active = true;
        if (control == CONTROL_MUTE) {
            return little_endian(audio, audio->muted, 1, setup);
        }
        if (control == CONTROL_VOLUME) {
            return little_endian(audio, (uint16_t)audio->volume, 2, setup);
        }
        if (control == CONTROL_RATE) {
            uint16_t length = rate_is_legacy(setup) ? RATE_BYTES_LEGACY : RATE_BYTES;
            return little_endian(audio, audio->rate, length, setup);
        }
        if (control == CONTROL_CLOCK_VALID) {
            return little_endian(audio, 1, 1, setup);
        }
        return stall();
    }
    if (control == CONTROL_VOLUME) {
        audio->host_active = true;
        switch (setup.request) {
        case REQUEST_GET_MIN:
            return little_endian(audio, (uint16_t)VOLUME_MIN, 2, setup);
        case REQUEST_GET_MAX:
            return little_endian(audio, (uint16_t)VOLUME_MAX, 2, setup);
        case REQUEST_GET_RES:
            return little_endian(audio, VOLUME_RESOLUTION, 2, setup);
        default:
            return stall();
        }
    }
    return stall();
}

static UsbReply class_out(UsbSetup setup)
{
    AudioControl control = control_of(setup);
    bool writable = control == CONTROL_MUTE || control == CONTROL_VOLUME || control == CONTROL_RATE;
    bool known = setup.request == REQUEST_SET_CUR && setup.length > 0 && writable;
    return known ? (UsbReply){USB_REPLY_RECEIVE, NULL, setup.length, USB_ACTION_NONE, 0} : stall();
}

static UsbReply set_interface(UsbAudio *audio, UsbSetup setup)
{
    if (setup.index == STREAMING_INTERFACE && setup.value <= LAST_ALT) {
        set_alt(audio, (uint8_t)setup.value);
        if (setup.value != 0) {
            audio->host_active = true;
        }
        return status(USB_ACTION_STREAM, setup.value);
    }
    bool fixed = setup.index == 0 || setup.index == USB_HID_INTERFACE;
    return fixed && setup.value == 0 ? status(USB_ACTION_NONE, 0) : stall();
}

static bool for_hid(UsbSetup setup)
{
    return (setup.index & 0xFF) == USB_HID_INTERFACE;
}

static UsbReply hid_descriptor(UsbSetup setup)
{
    uint8_t type = (uint8_t)(setup.value >> 8);
    if (type == DESCRIPTOR_HID_REPORT) {
        return data_reply(REPORT_DESCRIPTOR, sizeof REPORT_DESCRIPTOR, setup);
    }
    if (type == DESCRIPTOR_HID) {
        return data_reply(HID_DESCRIPTOR, sizeof HID_DESCRIPTOR, setup);
    }
    return stall();
}

static UsbReply hid_class_in(UsbAudio *audio, UsbSetup setup)
{
    switch (setup.request) {
    case REQUEST_HID_GET_REPORT:
        return little_endian(audio, audio->report, USB_HID_REPORT_LENGTH, setup);
    case REQUEST_HID_GET_IDLE:
        return little_endian(audio, 0, 1, setup);
    case REQUEST_HID_GET_PROTOCOL:
        return little_endian(audio, HID_REPORT_PROTOCOL, 1, setup);
    default:
        return stall();
    }
}

static UsbReply hid_class_out(UsbSetup setup)
{
    bool known = setup.request == REQUEST_HID_SET_IDLE || setup.request == REQUEST_HID_SET_PROTOCOL;
    return known ? status(USB_ACTION_NONE, 0) : stall();
}

static UsbSpeed other_speed(UsbSpeed speed)
{
    return speed == USB_SPEED_HIGH ? USB_SPEED_FULL : USB_SPEED_HIGH;
}

static UsbReply configuration(UsbAudio *audio, uint8_t type, UsbSpeed speed, UsbSetup setup)
{
    for (size_t index = 0; index < sizeof CONFIGURATION_DESCRIPTOR; index++) {
        audio->config[index] = CONFIGURATION_DESCRIPTOR[index];
    }
    audio->config[CONFIGURATION_TYPE_OFFSET] = type;
    uint8_t interface = 0;
    uint8_t alt = 0;
    for (size_t offset = 0; offset < sizeof CONFIGURATION_DESCRIPTOR;) {
        uint8_t length = audio->config[offset];
        if (length == 0) {
            break;
        }
        uint8_t kind = audio->config[offset + 1];
        if (kind == DESCRIPTOR_INTERFACE && length >= INTERFACE_DESCRIPTOR_SIZE) {
            interface = audio->config[offset + 2];
            alt = audio->config[offset + 3];
        } else if (kind == DESCRIPTOR_ENDPOINT && length >= ENDPOINT_DESCRIPTOR_SIZE) {
            if (interface == STREAMING_INTERFACE) {
                uint16_t packet = packet_for(alt, speed);
                audio->config[offset + 4] = (uint8_t)packet;
                audio->config[offset + 5] = (uint8_t)(packet >> 8);
            } else if (interface == USB_HID_INTERFACE) {
                audio->config[offset + 6] =
                    speed == USB_SPEED_HIGH ? USB_HID_INTERVAL_HIGH_SPEED : USB_HID_INTERVAL_MS;
            }
        }
        offset += length;
    }
    return data_reply(audio->config, sizeof audio->config, setup);
}

static bool own_descriptor(UsbSetup setup)
{
    uint8_t type = (uint8_t)(setup.value >> 8);
    return setup.request_type == TYPE_STANDARD_DEVICE_IN &&
           setup.request == REQUEST_GET_DESCRIPTOR &&
           (type == DESCRIPTOR_DEVICE || type == DESCRIPTOR_CONFIGURATION ||
            type == DESCRIPTOR_DEVICE_QUALIFIER || type == DESCRIPTOR_OTHER_SPEED_CONFIGURATION);
}

static UsbReply descriptor(UsbAudio *audio, UsbSetup setup)
{
    uint8_t type = (uint8_t)(setup.value >> 8);
    switch (type) {
    case DESCRIPTOR_DEVICE:
        return data_reply(DEVICE_DESCRIPTOR, sizeof DEVICE_DESCRIPTOR, setup);
    case DESCRIPTOR_CONFIGURATION:
        return configuration(audio, DESCRIPTOR_CONFIGURATION, audio->device->speed, setup);
    case DESCRIPTOR_DEVICE_QUALIFIER:
        return audio->device->high_speed_allowed
                   ? data_reply(DEVICE_QUALIFIER, sizeof DEVICE_QUALIFIER, setup)
                   : stall();
    case DESCRIPTOR_OTHER_SPEED_CONFIGURATION:
        return audio->device->high_speed_allowed
                   ? configuration(audio, DESCRIPTOR_OTHER_SPEED_CONFIGURATION,
                                   other_speed(audio->device->speed), setup)
                   : stall();
    default:
        return stall();
    }
}

static UsbReply standard(UsbAudio *audio, UsbSetup setup)
{
    UsbReply reply = usb_device_setup(audio->device, setup);
    if (reply.action == USB_ACTION_CONFIGURE) {
        set_alt(audio, 0);
    }
    return reply;
}

UsbReply usb_audio_setup(UsbAudio *audio, UsbSetup setup)
{
    if (own_descriptor(setup)) {
        return descriptor(audio, setup);
    }
    switch (setup.request_type) {
    case TYPE_CLASS_INTERFACE_IN:
        return for_hid(setup) ? hid_class_in(audio, setup) : class_in(audio, setup);
    case TYPE_CLASS_ENDPOINT_IN:
        return class_in(audio, setup);
    case TYPE_CLASS_INTERFACE_OUT:
        return for_hid(setup) ? hid_class_out(setup) : class_out(setup);
    case TYPE_CLASS_ENDPOINT_OUT:
        return class_out(setup);
    case TYPE_STANDARD_INTERFACE_IN:
        if (setup.request == REQUEST_GET_DESCRIPTOR && for_hid(setup)) {
            return hid_descriptor(setup);
        }
        return setup.request == REQUEST_GET_INTERFACE
                   ? little_endian(audio, setup.index == STREAMING_INTERFACE ? audio->alt : 0, 1,
                                   setup)
                   : standard(audio, setup);
    case TYPE_STANDARD_INTERFACE_OUT:
        return setup.request == REQUEST_SET_INTERFACE ? set_interface(audio, setup)
                                                      : standard(audio, setup);
    default:
        return standard(audio, setup);
    }
}

static int16_t clamped_volume(int32_t volume)
{
    return (int16_t)(volume < VOLUME_MIN ? VOLUME_MIN : volume > VOLUME_MAX ? VOLUME_MAX : volume);
}

static bool take_rate(UsbAudio *audio, uint32_t rate)
{
    if (!rate_supported(audio, rate)) {
        return false;
    }
    if (audio->rate != rate) {
        audio->rate = rate;
        audio->changes |= USB_AUDIO_CHANGED_FORMAT;
    }
    return true;
}

static uint32_t read_little_endian(const uint8_t *data, uint16_t length)
{
    uint32_t value = 0;
    for (uint16_t index = length; index > 0; index--) {
        value = value << 8 | data[index - 1];
    }
    return value;
}

UsbReply usb_audio_receive(UsbAudio *audio, UsbSetup setup, const uint8_t *data, uint16_t length)
{
    AudioControl control = control_of(setup);
    uint16_t needed = (uint16_t)(control == CONTROL_RATE
                                     ? (rate_is_legacy(setup) ? RATE_BYTES_LEGACY : RATE_BYTES)
                                 : control == CONTROL_VOLUME ? 2
                                 : control == CONTROL_MUTE   ? 1
                                                             : 0);
    if (control == CONTROL_NONE || control == CONTROL_CLOCK_VALID || length < needed) {
        return stall();
    }
    audio->host_active = true;
    uint32_t value = read_little_endian(data, needed);
    if (control == CONTROL_RATE) {
        return take_rate(audio, value) ? status(USB_ACTION_NONE, 0) : stall();
    }
    if (control == CONTROL_MUTE) {
        audio->muted = value != 0;
    } else {
        audio->volume = clamped_volume((int16_t)value);
    }
    audio->changes |= USB_AUDIO_CHANGED_VOLUME;
    return status(USB_ACTION_NONE, 0);
}

uint8_t usb_audio_take_changes(UsbAudio *audio)
{
    uint8_t changes = audio->changes;
    audio->changes = 0;
    return changes;
}

uint8_t usb_audio_sample_bytes(const UsbAudio *audio)
{
    return audio->alt == 0 ? 0 : (uint8_t)(audio->alt + 1);
}

void usb_audio_set_report(UsbAudio *audio, uint8_t report)
{
    audio->report = report;
}

uint8_t usb_audio_attenuation(const UsbAudio *audio)
{
    return audio->muted ? USB_AUDIO_MUTED : (uint8_t)(-audio->volume / VOLUME_RESOLUTION);
}
