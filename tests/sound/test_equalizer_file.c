#include <string.h>

#include "check.h"
#include "core/hash.h"
#include "sound/equalizer_file.h"

enum {
    VERSION_FIELD = 4,
    PRESET_FIELD = 6,
    GAINS_FIELD = 7,
    NAME_LENGTH_FIELD = 17,
    NAME_FIELD = 19,
    CHECKSUM_FIELD = 83,
    LEGACY_CHECKSUM_FIELD = 80
};

static EqualizerChoice custom_choice(void)
{
    EqualizerChoice choice = {.preset = EQUALIZER_PRESET_CUSTOM,
                              .custom_gains = {-12, -6, -3, 0, 2, 5, 9, 10, 11, 12},
                              .preset_name = "custom.txt"};
    return choice;
}

static void rewrite_checksum(uint8_t *bytes)
{
    uint32_t checksum = hash_update(HASH_START, bytes, CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (8 * index));
    }
}
static void rewrite_legacy_checksum(uint8_t *bytes)
{
    uint32_t checksum = hash_update(HASH_START, bytes, LEGACY_CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[LEGACY_CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (8 * index));
    }
}

static void the_default_is_off_and_flat(void)
{
    EqualizerChoice choice = equalizer_file_defaults();
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, choice.preset);
    for (int band = 0; band < EQUALIZER_CUSTOM_BANDS; band++) {
        CHECK_EQUAL(0, choice.custom_gains[band]);
    }
    CHECK_EQUAL('\0', choice.preset_name[0]);
    CHECK_EQUAL(0, equalizer_file_curve(&choice).band_count);
}

static void a_choice_survives_a_round_trip(void)
{
    EqualizerChoice saved = custom_choice();
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&saved, bytes);
    EqualizerChoice loaded = equalizer_file_defaults();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_CUSTOM, loaded.preset);
    for (int band = 0; band < EQUALIZER_CUSTOM_BANDS; band++) {
        CHECK_EQUAL(saved.custom_gains[band], loaded.custom_gains[band]);
    }
    CHECK(strcmp(saved.preset_name, loaded.preset_name) == 0);
}

static void a_corrupted_or_short_file_is_rejected(void)
{
    EqualizerChoice choice = custom_choice();
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&choice, bytes);
    CHECK(!equalizer_file_decode(bytes, EQUALIZER_FILE_SIZE - 1, &choice));
    bytes[GAINS_FIELD] ^= 1;
    CHECK(!equalizer_file_decode(bytes, sizeof bytes, &choice));
    uint8_t zeros[EQUALIZER_FILE_SIZE] = {0};
    CHECK(!equalizer_file_decode(zeros, sizeof zeros, &choice));
}

static void out_of_range_values_are_rejected(void)
{
    EqualizerChoice choice = custom_choice();
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&choice, bytes);
    bytes[PRESET_FIELD] = EQUALIZER_PRESET_COUNT;
    rewrite_checksum(bytes);
    CHECK(!equalizer_file_decode(bytes, sizeof bytes, &choice));
    equalizer_file_encode(&choice, bytes);
    bytes[GAINS_FIELD + 3] = 25;
    rewrite_checksum(bytes);
    CHECK(!equalizer_file_decode(bytes, sizeof bytes, &choice));
}

static void the_custom_curve_uses_ten_bands_from_31_hz_to_16_khz(void)
{
    EqualizerChoice choice = custom_choice();
    EqualizerCurve curve = equalizer_file_curve(&choice);
    CHECK_EQUAL(EQUALIZER_CUSTOM_BANDS, curve.band_count);
    CHECK_EQUAL(10, curve.band_count);
    CHECK_EQUAL(31, curve.bands[0].frequency_hz);
    CHECK_EQUAL(1000, curve.bands[5].frequency_hz);
    CHECK_EQUAL(16000, curve.bands[9].frequency_hz);
    CHECK_EQUAL(-120, curve.bands[0].gain_tenths);
    CHECK_EQUAL(120, curve.bands[9].gain_tenths);
}

static void legacy_presets_load_as_custom_or_off(void)
{
    EqualizerChoice choice = custom_choice();
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&choice, bytes);
    bytes[VERSION_FIELD] = 2;
    bytes[PRESET_FIELD] = 2;
    rewrite_legacy_checksum(bytes);
    EqualizerChoice loaded = equalizer_file_defaults();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, loaded.preset);
    bytes[PRESET_FIELD] = 7;
    rewrite_legacy_checksum(bytes);
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_CUSTOM, loaded.preset);
    CHECK_EQUAL(-12, loaded.custom_gains[1]);
}

static void a_version_one_file_still_loads(void)
{
    uint8_t bytes[20] = {'E', 'M', 'E', 'Q'};
    bytes[4] = 1;
    bytes[6] = 7;
    bytes[GAINS_FIELD] = 0;
    bytes[GAINS_FIELD + 6] = 7;
    uint32_t checksum = hash_update(HASH_START, bytes, 16);
    for (int index = 0; index < 4; index++) {
        bytes[16 + index] = (uint8_t)(checksum >> (8 * index));
    }
    EqualizerChoice loaded = equalizer_file_defaults();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_CUSTOM, loaded.preset);
    CHECK_EQUAL('\0', loaded.preset_name[0]);
    CHECK_EQUAL(-12, loaded.custom_gains[1]);
    CHECK_EQUAL(-5, loaded.custom_gains[9]);
}

enum {
    VERSION_FIVE_SIZE = 151,
    VERSION_FIVE_PRESET_FIELD = 6,
    VERSION_FIVE_CHECKSUM_FIELD = 147
};

static void version_five_checksum(uint8_t *bytes)
{
    uint32_t checksum = hash_update(HASH_START, bytes, VERSION_FIVE_CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[VERSION_FIVE_CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (8 * index));
    }
}

static void a_version_five_file_still_loads(void)
{
    uint8_t bytes[VERSION_FIVE_SIZE] = {'E', 'M', 'E', 'Q'};
    bytes[VERSION_FIELD] = 5;
    bytes[VERSION_FIVE_PRESET_FIELD] = 1;
    bytes[GAINS_FIELD] = 0;
    bytes[NAME_LENGTH_FIELD] = 6;
    memcpy(bytes + NAME_FIELD, "legacy", 6);
    version_five_checksum(bytes);
    EqualizerChoice loaded = equalizer_file_defaults();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_CUSTOM, loaded.preset);
    CHECK_EQUAL(-12, loaded.custom_gains[0]);
    CHECK(strcmp("legacy", loaded.preset_name) == 0);
    bytes[VERSION_FIVE_PRESET_FIELD] = 2;
    version_five_checksum(bytes);
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, loaded.preset);
    bytes[VERSION_FIVE_PRESET_FIELD] = 3;
    version_five_checksum(bytes);
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_FILE, loaded.preset);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_default_is_off_and_flat),
        TEST_CASE(a_choice_survives_a_round_trip),
        TEST_CASE(a_corrupted_or_short_file_is_rejected),
        TEST_CASE(out_of_range_values_are_rejected),
        TEST_CASE(the_custom_curve_uses_ten_bands_from_31_hz_to_16_khz),
        TEST_CASE(legacy_presets_load_as_custom_or_off),
        TEST_CASE(a_version_one_file_still_loads),
        TEST_CASE(a_version_five_file_still_loads),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
