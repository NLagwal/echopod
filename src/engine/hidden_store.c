#include "engine/hidden_store.h"
#include "core/hash.h"
#include "hal/storage.h"
#include <stddef.h>
const char HIDDEN_STORE_PATH[] = "/.echo/hidden.bin";
enum {
    HIDDEN_FILE_BYTES = 1 + 3 + HIDDEN_CAPACITY * (4 + HIDDEN_LABEL_BYTES),
    RECORD_SIZE = 4 + HIDDEN_LABEL_BYTES,
    KEY_OFFSET = 4
};
_Static_assert(sizeof(HiddenStore) == HIDDEN_FILE_BYTES, "the hidden store is its file");
static uint32_t get_u32(const uint8_t *bytes)
{
    uint32_t value;
    __builtin_memcpy(&value, bytes, 4);
    return value;
}
uint32_t hidden_store_key(const char *relative_path)
{
    size_t length = 0;
    while (relative_path[length] != '\0') {
        length++;
    }
    return hash_update(HASH_START, relative_path, length);
}
static bool read_file(uint8_t *bytes)
{
    HalFile file;
    if (!hal_file_open(&file, HIDDEN_STORE_PATH)) {
        return false;
    }
    bool read = file.size >= HIDDEN_FILE_BYTES &&
                hal_file_read(file, 0, bytes, HIDDEN_FILE_BYTES);
    hal_file_close(&file);
    return read && bytes[0] <= HIDDEN_CAPACITY;
}
void hidden_store_load(HiddenStore *store)
{
    uint8_t bytes[HIDDEN_FILE_BYTES];
    *store = (HiddenStore){0};
    if (!read_file(bytes)) {
        return;
    }
    __builtin_memcpy(store, bytes, HIDDEN_FILE_BYTES);
    for (int index = 0; index < store->count; index++) {
        store->records[index].label[HIDDEN_LABEL_BYTES - 1] = '\0';
    }
}
void hidden_store_load_keys(uint32_t *keys, uint8_t *count)
{
    uint8_t bytes[HIDDEN_FILE_BYTES];
    *count = 0;
    if (!read_file(bytes)) {
        return;
    }
    *count = bytes[0];
    for (int index = 0; index < *count; index++) {
        keys[index] = get_u32(bytes + KEY_OFFSET + index * RECORD_SIZE);
    }
}
bool hidden_store_save(const HiddenStore *store)
{
    uint8_t bytes[HIDDEN_FILE_BYTES];
    __builtin_memcpy(bytes, store, HIDDEN_FILE_BYTES);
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
    __builtin_memset(record->label, 0, HIDDEN_LABEL_BYTES);
    size_t length = 0;
    while (label[length] != '\0' && length + 1 < HIDDEN_LABEL_BYTES) {
        length++;
    }
    __builtin_memcpy(record->label, label, length);
    store->count++;
    return 0;
}
bool hidden_store_remove(HiddenStore *store, int index)
{
    if (index < 0 || index >= store->count) {
        return false;
    }
    __builtin_memmove(&store->records[index], &store->records[index + 1],
                      (size_t)(store->count - index - 1) * sizeof(HiddenRecord));
    store->count--;
    return true;
}
