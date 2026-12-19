#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/i18n.h"
#include "settings/settings.h"

enum {
    PATH_CAPACITY = 1024,
    PACK_LIMIT = 0x3000,
    LANGUAGE_PACK_COUNT = 9
};

static const char PACK_PATHS[] = ECHO_LANGUAGE_PACK_PATHS;

static uint32_t read_language_pack(int language, uint8_t *pack)
{
    const char *cursor = PACK_PATHS;
    for (int index = 0; index < language && cursor != NULL; index++) {
        cursor = strchr(cursor, '|');
        cursor = cursor != NULL ? cursor + 1 : NULL;
    }
    if (cursor == NULL) {
        return 0;
    }
    char path[PATH_CAPACITY];
    size_t length = strcspn(cursor, "|");
    CHECK(length < sizeof path);
    memcpy(path, cursor, length);
    path[length] = '\0';
    FILE *file = fopen(path, "rb");
    CHECK(file != NULL);
    size_t size = fread(pack, 1, PACK_LIMIT + 1, file);
    fclose(file);
    return (uint32_t)size;
}

static void supported_language_packs_attach_and_translate(void)
{
    static uint8_t pack[PACK_LIMIT + 1];
    for (int language = 0; language < LANGUAGE_PACK_COUNT; language++) {
        uint32_t size = read_language_pack(language, pack);
        CHECK(size > 0 && size <= PACK_LIMIT);
        CHECK(i18n_attach(pack, size));
        i18n_detach();
    }
    CHECK(strchr(PACK_PATHS, '|') != NULL);
    CHECK(strstr(strrchr(PACK_PATHS, '|'), "ru.bin") != NULL);
    uint32_t size = read_language_pack(1, pack);
    CHECK(i18n_attach(pack, size));
    CHECK(strcmp("Einstellungen", i18n_text(STR_MENU_SETTINGS)) == 0);
    i18n_detach();
    size = read_language_pack(8, pack);
    CHECK(i18n_attach(pack, size));
    CHECK(strcmp("Настройки", i18n_text(STR_MENU_SETTINGS)) == 0);
    i18n_detach();
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(supported_language_packs_attach_and_translate),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
