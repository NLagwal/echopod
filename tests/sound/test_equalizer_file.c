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
    LEGACY_CHECKSUM_FIELD = 80,
    VERSION_FIVE_SIZE = 151,
    VERSION_FIVE_CHECKSUM_FIELD = 147
};

static EqualizerChoice file_choice(void)
{
    EqualizerChoice choice = {.preset = EQUALIZER_PRESET_FILE, .preset_name = "custom.txt"};
    return choice;
}

static void rewrite_checksum(uint8_t *bytes)
{
    uint32_t checksum = hash_update(HASH_START, bytes, CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (8 * index));
    }
}

static void rewrite_legacy_checksum(uint8_t *bytes, int field)
{
    uint32_t checksum = hash_update(HASH_START, bytes, (uint32_t)field);
    for (int index = 0; index < 4; index++) {
        bytes[field + index] = (uint8_t)(checksum >> (8 * index));
    }
}

static void the_default_is_off(void)
{
    EqualizerChoice choice = equalizer_file_defaults();
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, choice.preset);
    CHECK_EQUAL('\0', choice.preset_name[0]);
}

static void a_choice_survives_a_round_trip(void)
{
    EqualizerChoice saved = file_choice();
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&saved, bytes);
    EqualizerChoice loaded = equalizer_file_defaults();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_FILE, loaded.preset);
    CHECK(strcmp(saved.preset_name, loaded.preset_name) == 0);
}

static void a_corrupted_or_short_file_is_rejected(void)
{
    EqualizerChoice choice = file_choice();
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
    EqualizerChoice choice = file_choice();
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&choice, bytes);
    bytes[PRESET_FIELD] = 3;
    rewrite_checksum(bytes);
    CHECK(!equalizer_file_decode(bytes, sizeof bytes, &choice));
}

static void legacy_custom_presets_load_as_off(void)
{
    EqualizerChoice choice = file_choice();
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&choice, bytes);
    bytes[PRESET_FIELD] = 1;
    rewrite_checksum(bytes);
    EqualizerChoice loaded = file_choice();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, loaded.preset);
    bytes[VERSION_FIELD] = 2;
    bytes[PRESET_FIELD] = 7;
    rewrite_legacy_checksum(bytes, LEGACY_CHECKSUM_FIELD);
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, loaded.preset);
    bytes[PRESET_FIELD] = 8;
    rewrite_legacy_checksum(bytes, LEGACY_CHECKSUM_FIELD);
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_FILE, loaded.preset);
}

static void a_version_one_file_still_loads(void)
{
    uint8_t bytes[20] = {'E', 'M', 'E', 'Q'};
    bytes[4] = 1;
    bytes[6] = 7;
    uint32_t checksum = hash_update(HASH_START, bytes, 16);
    for (int index = 0; index < 4; index++) {
        bytes[16 + index] = (uint8_t)(checksum >> (8 * index));
    }
    EqualizerChoice loaded = equalizer_file_defaults();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, loaded.preset);
}

static void a_version_five_file_still_loads(void)
{
    uint8_t bytes[VERSION_FIVE_SIZE] = {'E', 'M', 'E', 'Q'};
    bytes[VERSION_FIELD] = 5;
    bytes[PRESET_FIELD] = 3;
    bytes[NAME_LENGTH_FIELD] = 6;
    memcpy(bytes + NAME_FIELD, "legacy", 6);
    rewrite_legacy_checksum(bytes, VERSION_FIVE_CHECKSUM_FIELD);
    EqualizerChoice loaded = equalizer_file_defaults();
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_FILE, loaded.preset);
    CHECK(strcmp("legacy", loaded.preset_name) == 0);
    bytes[PRESET_FIELD] = 1;
    rewrite_legacy_checksum(bytes, VERSION_FIVE_CHECKSUM_FIELD);
    CHECK(equalizer_file_decode(bytes, sizeof bytes, &loaded));
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, loaded.preset);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_default_is_off),
        TEST_CASE(a_choice_survives_a_round_trip),
        TEST_CASE(a_corrupted_or_short_file_is_rejected),
        TEST_CASE(out_of_range_values_are_rejected),
        TEST_CASE(legacy_custom_presets_load_as_off),
        TEST_CASE(a_version_one_file_still_loads),
        TEST_CASE(a_version_five_file_still_loads),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
