#include "sound/equalizer_file.h"

#include "core/hash.h"

enum {
    VERSION = 4,
    VERSION_5 = 5,
    VERSION_3 = 3,
    VERSION_2 = 2,
    VERSION_1 = 1,
    VERSION_1_SIZE = 20,
    VERSION_3_SIZE = 84,
    VERSION_5_SIZE = 151,
    VERSION_5_CHECKSUM_FIELD = 147,
    VERSION_1_GAINS = 7,
    VERSION_3_NAME_LENGTH_FIELD = 14,
    VERSION_3_NAME_FIELD = 16,
    VERSION_3_CHECKSUM_FIELD = 80,
    MAGIC_SIZE = 4,
    VERSION_FIELD = 4,
    PRESET_FIELD = 6,
    GAINS_FIELD = 7,
    FILE_GAINS = 10,
    NAME_LENGTH_FIELD = GAINS_FIELD + FILE_GAINS,
    NAME_FIELD = NAME_LENGTH_FIELD + 2,
    CHECKSUM_FIELD = NAME_FIELD + EQUALIZER_PRESET_NAME_CAPACITY,
    VERSION_1_CHECKSUM_FIELD = 16,
    BITS_PER_BYTE = 8
};

_Static_assert(CHECKSUM_FIELD + 4 == EQUALIZER_FILE_SIZE, "the EQ file ends with its checksum");

static const uint8_t MAGIC[MAGIC_SIZE] = {'E', 'M', 'E', 'Q'};

EqualizerChoice equalizer_file_defaults(void)
{
    return (EqualizerChoice){.preset = EQUALIZER_PRESET_OFF};
}

static uint32_t checksum_of(const uint8_t *bytes, uint32_t field)
{
    return hash_update(HASH_START, bytes, field);
}

void equalizer_file_encode(const EqualizerChoice *choice, uint8_t *bytes)
{
    for (int index = 0; index < EQUALIZER_FILE_SIZE; index++) {
        bytes[index] = index < MAGIC_SIZE ? MAGIC[index] : 0;
    }
    bytes[VERSION_FIELD] = VERSION;
    bytes[PRESET_FIELD] = choice->preset == EQUALIZER_PRESET_FILE ? 2 : 0;
    uint32_t length = 0;
    while (length + 1 < EQUALIZER_PRESET_NAME_CAPACITY && choice->preset_name[length] != '\0') {
        length++;
    }
    bytes[NAME_LENGTH_FIELD] = (uint8_t)length;
    for (uint32_t index = 0; index < length; index++) {
        bytes[NAME_FIELD + index] = (uint8_t)choice->preset_name[index];
    }
    uint32_t checksum = checksum_of(bytes, CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (BITS_PER_BYTE * index));
    }
}

static bool magic_valid(const uint8_t *bytes)
{
    for (int index = 0; index < MAGIC_SIZE; index++) {
        if (bytes[index] != MAGIC[index]) {
            return false;
        }
    }
    return true;
}

static bool header_valid(const uint8_t *bytes, uint32_t checksum_field, uint8_t version)
{
    uint32_t checksum = 0;
    for (int index = 3; index >= 0; index--) {
        checksum = checksum << BITS_PER_BYTE | bytes[checksum_field + (uint32_t)index];
    }
    return magic_valid(bytes) && bytes[VERSION_FIELD] == version &&
           checksum == checksum_of(bytes, checksum_field);
}

static uint8_t decoded_preset(const uint8_t *bytes)
{
    uint8_t raw = bytes[PRESET_FIELD];
    uint8_t version = bytes[VERSION_FIELD];
    if (version == VERSION) {
        return raw == 0 || raw == 1 ? EQUALIZER_PRESET_OFF
               : raw == 2           ? EQUALIZER_PRESET_FILE
                                    : 0xFF;
    }
    if (version == VERSION_5) {
        return raw <= 2 ? EQUALIZER_PRESET_OFF : raw == 3 ? EQUALIZER_PRESET_FILE : 0xFF;
    }
    if (raw == 8) {
        return EQUALIZER_PRESET_FILE;
    }
    return raw <= 7 ? EQUALIZER_PRESET_OFF : 0xFF;
}

static bool values_valid(const uint8_t *bytes, bool has_name, int name_length_field)
{
    if (decoded_preset(bytes) == 0xFF) {
        return false;
    }
    return !has_name || bytes[name_length_field] < EQUALIZER_PRESET_NAME_CAPACITY;
}

static void decode_common(const uint8_t *bytes, EqualizerChoice *choice, int length_field,
                          int name_field)
{
    choice->preset = (EqualizerPreset)decoded_preset(bytes);
    uint32_t length = bytes[length_field];
    for (uint32_t index = 0; index < length; index++) {
        choice->preset_name[index] = (char)bytes[name_field + (int)index];
    }
    choice->preset_name[length] = '\0';
}

bool equalizer_file_decode(const uint8_t *bytes, uint32_t length, EqualizerChoice *choice)
{
    if (length < VERSION_1_SIZE || !magic_valid(bytes)) {
        return false;
    }
    uint8_t version = bytes[VERSION_FIELD];
    if (version == VERSION) {
        if (length < EQUALIZER_FILE_SIZE || !header_valid(bytes, CHECKSUM_FIELD, VERSION) ||
            !values_valid(bytes, true, NAME_LENGTH_FIELD)) {
            return false;
        }
        *choice = equalizer_file_defaults();
        decode_common(bytes, choice, NAME_LENGTH_FIELD, NAME_FIELD);
        return true;
    }
    if (version == VERSION_5) {
        if (length < VERSION_5_SIZE || !header_valid(bytes, VERSION_5_CHECKSUM_FIELD, VERSION_5) ||
            !values_valid(bytes, true, NAME_LENGTH_FIELD)) {
            return false;
        }
        *choice = equalizer_file_defaults();
        decode_common(bytes, choice, NAME_LENGTH_FIELD, NAME_FIELD);
        return true;
    }
    if (version == VERSION_3 || version == VERSION_2) {
        if (length < VERSION_3_SIZE || !header_valid(bytes, VERSION_3_CHECKSUM_FIELD, version) ||
            !values_valid(bytes, true, VERSION_3_NAME_LENGTH_FIELD)) {
            return false;
        }
        *choice = equalizer_file_defaults();
        decode_common(bytes, choice, VERSION_3_NAME_LENGTH_FIELD, VERSION_3_NAME_FIELD);
        return true;
    }
    if (version == VERSION_1) {
        if (!header_valid(bytes, VERSION_1_CHECKSUM_FIELD, VERSION_1) ||
            !values_valid(bytes, false, 0)) {
            return false;
        }
        *choice = equalizer_file_defaults();
        choice->preset = (EqualizerPreset)decoded_preset(bytes);
        return true;
    }
    return false;
}
