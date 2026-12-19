#include "sound/equalizer_file.h"

#include "core/hash.h"
#include "core/resident.h"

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
    NAME_LENGTH_FIELD = GAINS_FIELD + EQUALIZER_CUSTOM_BANDS,
    NAME_FIELD = NAME_LENGTH_FIELD + 2,
    CHECKSUM_FIELD = NAME_FIELD + EQUALIZER_PRESET_NAME_CAPACITY,
    VERSION_1_CHECKSUM_FIELD = 16,
    GAIN_OFFSET = -EQUALIZER_GAIN_MIN_DB,
    GAIN_STEPS = EQUALIZER_GAIN_MAX_DB - EQUALIZER_GAIN_MIN_DB,
    BITS_PER_BYTE = 8
};

static const uint8_t LEGACY_BANDS[VERSION_1_GAINS] = {1, 2, 4, 5, 6, 8, 9};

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
    bytes[PRESET_FIELD] = (uint8_t)choice->preset;
    for (int band = 0; band < EQUALIZER_CUSTOM_BANDS; band++) {
        bytes[GAINS_FIELD + band] = (uint8_t)(choice->custom_gains[band] + GAIN_OFFSET);
    }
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
    if (bytes[VERSION_FIELD] == VERSION) {
        return raw <= EQUALIZER_PRESET_FILE ? raw : 0xFF;
    }
    if (bytes[VERSION_FIELD] == VERSION_5) {
        return raw <= EQUALIZER_PRESET_CUSTOM ? raw
               : raw == 2                     ? EQUALIZER_PRESET_OFF
               : raw == 3                     ? EQUALIZER_PRESET_FILE
                                              : 0xFF;
    }
    if (raw == 7) {
        return EQUALIZER_PRESET_CUSTOM;
    }
    if (raw == 8) {
        return EQUALIZER_PRESET_FILE;
    }
    return raw <= 6 ? EQUALIZER_PRESET_OFF : 0xFF;
}

static bool values_valid(const uint8_t *bytes, int gains, bool has_name, int name_length_field)
{
    if (decoded_preset(bytes) == 0xFF) {
        return false;
    }
    for (int band = 0; band < gains; band++) {
        if (bytes[GAINS_FIELD + band] > GAIN_STEPS) {
            return false;
        }
    }
    if (has_name && bytes[name_length_field] >= EQUALIZER_PRESET_NAME_CAPACITY) {
        return false;
    }
    return true;
}

static void decode_common(const uint8_t *bytes, EqualizerChoice *choice, bool legacy)
{
    choice->preset = (EqualizerPreset)decoded_preset(bytes);
    if (legacy) {
        for (int band = 0; band < VERSION_1_GAINS; band++) {
            choice->custom_gains[LEGACY_BANDS[band]] =
                (int8_t)(bytes[GAINS_FIELD + band] - GAIN_OFFSET);
        }
        return;
    }
    for (int band = 0; band < EQUALIZER_CUSTOM_BANDS; band++) {
        choice->custom_gains[band] = (int8_t)(bytes[GAINS_FIELD + band] - GAIN_OFFSET);
    }
}

static void copy_name(const uint8_t *bytes, EqualizerChoice *choice, int length_field,
                      int name_field)
{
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
    bool legacy = version != VERSION;
    int gains = legacy ? VERSION_1_GAINS : EQUALIZER_CUSTOM_BANDS;
    int name_length_field = legacy ? VERSION_3_NAME_LENGTH_FIELD : NAME_LENGTH_FIELD;
    int name_field = legacy ? VERSION_3_NAME_FIELD : NAME_FIELD;
    int checksum_field = legacy ? VERSION_3_CHECKSUM_FIELD : CHECKSUM_FIELD;
    uint32_t size = legacy ? VERSION_3_SIZE : EQUALIZER_FILE_SIZE;
    if (version == VERSION_1) {
        if (!header_valid(bytes, VERSION_1_CHECKSUM_FIELD, VERSION_1) ||
            !values_valid(bytes, VERSION_1_GAINS, false, 0)) {
            return false;
        }
    } else if (version == VERSION_5) {
    } else if ((version != VERSION && version != VERSION_3 && version != VERSION_2) ||
               length < size || !header_valid(bytes, (uint32_t)checksum_field, version) ||
               !values_valid(bytes, gains, true, name_length_field)) {
        return false;
    }
    if (version == VERSION_5) {
        if (length < VERSION_5_SIZE || !header_valid(bytes, VERSION_5_CHECKSUM_FIELD, VERSION_5) ||
            !values_valid(bytes, EQUALIZER_CUSTOM_BANDS, true, NAME_LENGTH_FIELD)) {
            return false;
        }
        *choice = equalizer_file_defaults();
        decode_common(bytes, choice, false);
        copy_name(bytes, choice, NAME_LENGTH_FIELD, NAME_FIELD);
        return true;
    }
    *choice = equalizer_file_defaults();
    decode_common(bytes, choice, legacy);
    if (version != VERSION_1) {
        copy_name(bytes, choice, name_length_field, name_field);
    }
    return true;
}

EqualizerCurve equalizer_file_curve(const EqualizerChoice *choice)
{
    if (choice->preset == EQUALIZER_PRESET_FILE) {
        return (EqualizerCurve){0};
    }
    return equalizer_presets_curve(choice->preset, choice->custom_gains);
}
