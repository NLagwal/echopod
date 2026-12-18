#include "engine/hidden_store.h"
#include "core/hash.h"
#include "hal/storage.h"
#include <stddef.h>
#include <string.h>
const char HIDDEN_STORE_PATH[] = "/.echo/hidden.bin";
enum {
    MAGIC_BYTES = 4,
    HEADER_BYTES = 8,
    RECORD_BYTES = 4 + HIDDEN_LABEL_BYTES,
    BODY_BYTES = HIDDEN_CAPACITY * RECORD_BYTES,
    CHECKSUM_BYTES = 4,
    FILE_BYTES = HEADER_BYTES + BODY_BYTES + CHECKSUM_BYTES,
    VERSION = 1
};
static const uint8_t MAGIC[MAGIC_BYTES] = {'E', 'M', 'H', 'D'};
static void put_u32(uint8_t *bytes, uint32_t value)
{
    for (int index = 0; index < 4; index++) {
        bytes[index] = (uint8_t)(value >> (8 * index));
    }
}
static uint32_t get_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}
uint32_t hidden_store_key(const char *relative_path)
{
    return hash_update(HASH_START, relative_path, strlen(relative_path));
}
static void encode(const HiddenStore *store, uint8_t *bytes)
{
    memset(bytes, 0, FILE_BYTES);
    for (int index = 0; index < MAGIC_BYTES; index++) {
        bytes[index] = MAGIC[index];
    }
    bytes[4] = VERSION;
    bytes[5] = store->count;
    for (int index = 0; index < store->count && index < HIDDEN_CAPACITY; index++) {
        uint8_t *record = bytes + HEADER_BYTES + index * RECORD_BYTES;
        put_u32(record, store->records[index].key);
        memcpy(record + 4, store->records[index].label, HIDDEN_LABEL_BYTES);
        record[4 + HIDDEN_LABEL_BYTES - 1] = '\0';
    }
    put_u32(bytes + HEADER_BYTES + BODY_BYTES,
            hash_update(HASH_START, bytes, HEADER_BYTES + BODY_BYTES));
}
static bool decode(const uint8_t *bytes, HiddenStore *store)
{
    for (int index = 0; index < MAGIC_BYTES; index++) {
        if (bytes[index] != MAGIC[index]) {
            return false;
        }
    }
    if (bytes[4] != VERSION || bytes[5] > HIDDEN_CAPACITY ||
        get_u32(bytes + HEADER_BYTES + BODY_BYTES) !=
            hash_update(HASH_START, bytes, HEADER_BYTES + BODY_BYTES)) {
        return false;
    }
    store->count = bytes[5];
    for (int index = 0; index < store->count; index++) {
        const uint8_t *record = bytes + HEADER_BYTES + index * RECORD_BYTES;
        store->records[index].key = get_u32(record);
        memcpy(store->records[index].label, record + 4, HIDDEN_LABEL_BYTES);
        store->records[index].label[HIDDEN_LABEL_BYTES - 1] = '\0';
    }
    return true;
}
void hidden_store_load(HiddenStore *store)
{
    uint8_t bytes[FILE_BYTES];
    HalFile file;
    *store = (HiddenStore){0};
    if (!hal_file_open(&file, HIDDEN_STORE_PATH)) {
        return;
    }
    bool read = file.size >= FILE_BYTES && hal_file_read(file, 0, bytes, sizeof bytes);
    hal_file_close(&file);
    if (!read || !decode(bytes, store)) {
        *store = (HiddenStore){0};
    }
}
bool hidden_store_save(const HiddenStore *store)
{
    uint8_t bytes[FILE_BYTES];
    encode(store, bytes);
    return hal_file_write(HIDDEN_STORE_PATH, bytes, sizeof bytes);
}
bool hidden_store_contains(const HiddenStore *store, uint32_t key)
{
    for (int index = 0; index < store->count; index++) {
        if (store->records[index].key == key) {
            return true;
        }
    }
    return false;
}
int hidden_store_add(HiddenStore *store, const char *relative_path, const char *label)
{
    uint32_t key = hidden_store_key(relative_path);
    if (hidden_store_contains(store, key)) {
        return 1;
    }
    if (store->count >= HIDDEN_CAPACITY) {
        return -1;
    }
    HiddenRecord *record = &store->records[store->count];
    record->key = key;
    size_t length = 0;
    while (label[length] != '\0' && length + 1 < HIDDEN_LABEL_BYTES) {
        record->label[length] = label[length];
        length++;
    }
    record->label[length] = '\0';
    store->count++;
    return 0;
}
bool hidden_store_remove(HiddenStore *store, int index)
{
    if (index < 0 || index >= store->count) {
        return false;
    }
    for (int at = index + 1; at < store->count; at++) {
        store->records[at - 1] = store->records[at];
    }
    store->count--;
    return true;
}
