#pragma once
#include <stdbool.h>
#include <stdint.h>
extern const char HIDDEN_STORE_PATH[];
enum {
    HIDDEN_CAPACITY = 8,
    HIDDEN_LABEL_BYTES = 24
};
typedef struct HiddenRecord {
    uint32_t key;
    char label[HIDDEN_LABEL_BYTES];
} HiddenRecord;
typedef struct HiddenStore {
    uint8_t count;
    HiddenRecord records[HIDDEN_CAPACITY];
} HiddenStore;
uint32_t hidden_store_key(const char *relative_path);
void hidden_store_load(HiddenStore *store);
void hidden_store_load_keys(uint32_t *keys, uint8_t *count);
bool hidden_store_save(const HiddenStore *store);
bool hidden_store_contains(const HiddenStore *store, uint32_t key);
int hidden_store_add(HiddenStore *store, const char *relative_path, const char *label);
bool hidden_store_remove(HiddenStore *store, int index);
