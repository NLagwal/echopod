#include "sound/equalizer_file.h"

#include "core/hash.h"

enum {
    VERSION = 5,
    VERSION_4 = 4,
    VERSION_3 = 3,
    VERSION_2 = 2,
    VERSION_1 = 1,
    VERSION_1_SIZE = 20,
    VERSION_3_SIZE = 84,
    VERSION_4_SIZE = 87,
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
    PARAM_FIELD = NAME_FIELD + EQUALIZER_PRESET_NAME_CAPACITY,
    PARAM_BAND_BYTES = 6,
    CHECKSUM_FIELD = PARAM_FIELD + 4 + EQUALIZER_PARAMETRIC_BANDS * PARAM_BAND_BYTES,
    VERSION_1_CHECKSUM_FIELD = 16,
    GAIN_OFFSET = -EQUALIZER_GAIN_MIN_DB,
    GAIN_STEPS = EQUALIZER_GAIN_MAX_DB - EQUALIZER_GAIN_MIN_DB,
    BITS_PER_BYTE = 8,
    MIN_FREQUENCY_HZ = 20,
    MAX_FREQUENCY_HZ = 20000
};

_Static_assert(CHECKSUM_FIELD + 4 == EQUALIZER_FILE_SIZE, "the EQ file ends with its checksum");

static const uint8_t LEGACY_BANDS[VERSION_1_GAINS] = {1, 2, 4, 5, 6, 8, 9};
static const uint8_t MAGIC[MAGIC_SIZE] = {'E', 'M', 'E', 'Q'};

EqualizerChoice equalizer_file_defaults(void)
{
    EqualizerChoice choice = {.preset = EQUALIZER_PRESET_OFF,
                              .param_count = 1,
                              .param_preamp_set = true,
                              .param_preamp_tenths = 0};
    choice.param_bands[0] = (EqualizerBand){
        .frequency_hz = 1000, .gain_tenths = 0, .q_hundredths = 100, .filter = EQUALIZER_PEAK};
    return choice;
}

static uint32_t checksum_of(const uint8_t *bytes, uint32_t field)
{
    return hash_update(HASH_START, bytes, field);
}

static void put_u16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> BITS_PER_BYTE);
}

static uint16_t get_u16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << BITS_PER_BYTE));
}

static void put_tenths(uint8_t *bytes, int16_t value)
{
    put_u16(bytes, (uint16_t)value);
}

static int16_t get_tenths(const uint8_t *bytes)
{
    return (int16_t)get_u16(bytes);
}

void equalizer_file_encode(const EqualizerChoice *choice, uint8_t *bytes)
{
    __builtin_memset(bytes, 0, EQUALIZER_FILE_SIZE);
    __builtin_memcpy(bytes, MAGIC, MAGIC_SIZE);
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
        bytes[NAME_FIELD + (int)index] = (uint8_t)choice->preset_name[index];
    }
    uint8_t count = choice->param_count <= EQUALIZER_PARAMETRIC_BANDS
                        ? choice->param_count
                        : (uint8_t)EQUALIZER_PARAMETRIC_BANDS;
    bytes[PARAM_FIELD] = count;
    bytes[PARAM_FIELD + 1] = choice->param_preamp_set ? 1 : 0;
    put_tenths(bytes + PARAM_FIELD + 2, choice->param_preamp_tenths);
    for (int band = 0; band < EQUALIZER_PARAMETRIC_BANDS; band++) {
        uint8_t *record = bytes + PARAM_FIELD + 4 + band * PARAM_BAND_BYTES;
        EqualizerBand value = band < count ? choice->param_bands[band] : (EqualizerBand){0};
        put_u16(record, value.frequency_hz);
        record[2] = (uint8_t)(int8_t)value.gain_tenths;
        put_u16(record + 3, value.q_hundredths);
        record[5] = value.filter;
    }
    uint32_t checksum = checksum_of(bytes, CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (BITS_PER_BYTE * index));
    }
}

static bool magic_valid(const uint8_t *bytes)
{
    return __builtin_memcmp(bytes, MAGIC, MAGIC_SIZE) == 0;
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
        return raw <= EQUALIZER_PRESET_FILE ? raw : 0xFF;
    }
    if (version == VERSION_4) {
        return raw == 0   ? EQUALIZER_PRESET_OFF
               : raw == 1 ? EQUALIZER_PRESET_CUSTOM
               : raw == 2 ? EQUALIZER_PRESET_FILE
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

static bool parametric_valid(const uint8_t *bytes)
{
    uint8_t count = bytes[PARAM_FIELD];
    if (count > EQUALIZER_PARAMETRIC_BANDS || bytes[PARAM_FIELD + 1] > 1) {
        return false;
    }
    int16_t preamp = get_tenths(bytes + PARAM_FIELD + 2);
    if (preamp < EQUALIZER_PREAMP_MIN_TENTHS || preamp > EQUALIZER_PREAMP_MAX_TENTHS) {
        return false;
    }
    for (int band = 0; band < count; band++) {
        const uint8_t *record = bytes + PARAM_FIELD + 4 + band * PARAM_BAND_BYTES;
        uint16_t frequency = get_u16(record);
        int16_t gain = (int8_t)record[2];
        uint16_t q = get_u16(record + 3);
        if (frequency < MIN_FREQUENCY_HZ || frequency > MAX_FREQUENCY_HZ ||
            gain < EQUALIZER_GAIN_MIN_TENTHS || gain > EQUALIZER_GAIN_MAX_TENTHS ||
            q < EQUALIZER_Q_MIN_HUNDREDTHS || q > EQUALIZER_Q_MAX_HUNDREDTHS ||
            record[5] > EQUALIZER_HIGH_SHELF) {
            return false;
        }
    }
    return true;
}

static void decode_gains(const uint8_t *bytes, EqualizerChoice *choice, bool legacy)
{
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

static void decode_name(const uint8_t *bytes, EqualizerChoice *choice, int length_field,
                        int name_field)
{
    uint32_t length = bytes[length_field];
    for (uint32_t index = 0; index < length; index++) {
        choice->preset_name[index] = (char)bytes[name_field + (int)index];
    }
    choice->preset_name[length] = '\0';
}

static void decode_parametric(const uint8_t *bytes, EqualizerChoice *choice)
{
    choice->param_count = bytes[PARAM_FIELD];
    choice->param_preamp_set = bytes[PARAM_FIELD + 1] != 0;
    choice->param_preamp_tenths = get_tenths(bytes + PARAM_FIELD + 2);
    for (int band = 0; band < choice->param_count; band++) {
        const uint8_t *record = bytes + PARAM_FIELD + 4 + band * PARAM_BAND_BYTES;
        choice->param_bands[band] = (EqualizerBand){.frequency_hz = get_u16(record),
                                                    .gain_tenths = (int8_t)record[2],
                                                    .q_hundredths = get_u16(record + 3),
                                                    .filter = record[5]};
    }
}

bool equalizer_file_decode(const uint8_t *bytes, uint32_t length, EqualizerChoice *choice)
{
    if (length < VERSION_1_SIZE || !magic_valid(bytes)) {
        return false;
    }
    uint8_t version = bytes[VERSION_FIELD];
    *choice = equalizer_file_defaults();
    choice->preset = (EqualizerPreset)decoded_preset(bytes);
    if (version == VERSION_1) {
        if (!header_valid(bytes, VERSION_1_CHECKSUM_FIELD, VERSION_1) ||
            !values_valid(bytes, VERSION_1_GAINS, false, 0)) {
            return false;
        }
        decode_gains(bytes, choice, true);
        return true;
    }
    if (version == VERSION) {
        if (length < EQUALIZER_FILE_SIZE || !header_valid(bytes, CHECKSUM_FIELD, VERSION) ||
            !values_valid(bytes, EQUALIZER_CUSTOM_BANDS, true, NAME_LENGTH_FIELD) ||
            !parametric_valid(bytes)) {
            return false;
        }
        decode_gains(bytes, choice, false);
        decode_name(bytes, choice, NAME_LENGTH_FIELD, NAME_FIELD);
        decode_parametric(bytes, choice);
        return true;
    }
    if (version == VERSION_4) {
        if (length < VERSION_4_SIZE || !header_valid(bytes, PARAM_FIELD, VERSION_4) ||
            !values_valid(bytes, EQUALIZER_CUSTOM_BANDS, true, NAME_LENGTH_FIELD)) {
            return false;
        }
        decode_gains(bytes, choice, false);
        decode_name(bytes, choice, NAME_LENGTH_FIELD, NAME_FIELD);
        return true;
    }
    if (version == VERSION_3 || version == VERSION_2) {
        if (length < VERSION_3_SIZE || !header_valid(bytes, VERSION_3_CHECKSUM_FIELD, version) ||
            !values_valid(bytes, VERSION_1_GAINS, true, VERSION_3_NAME_LENGTH_FIELD)) {
            return false;
        }
        decode_gains(bytes, choice, true);
        decode_name(bytes, choice, VERSION_3_NAME_LENGTH_FIELD, VERSION_3_NAME_FIELD);
        return true;
    }
    return false;
}

EqualizerCurve equalizer_file_curve(const EqualizerChoice *choice)
{
    if (choice->preset == EQUALIZER_PRESET_FILE) {
        return (EqualizerCurve){0};
    }
    if (choice->preset == EQUALIZER_PRESET_PARAMETRIC) {
        EqualizerCurve curve = {.band_count = choice->param_count,
                                .preamp_set = choice->param_preamp_set ? 1 : 0,
                                .preamp_tenths = choice->param_preamp_tenths};
        for (int band = 0; band < choice->param_count && band < EQUALIZER_PARAMETRIC_BANDS;
             band++) {
            curve.bands[band] = choice->param_bands[band];
        }
        return curve;
    }
    return equalizer_presets_curve(choice->preset, choice->custom_gains);
}
