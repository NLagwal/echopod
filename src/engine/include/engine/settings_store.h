#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "engine/player.h"
#include "settings/settings.h"

extern const char SETTINGS_STORE_PATH[];

typedef struct SettingsStore {
    Settings settings;
    uint32_t saved_hash;
    bool has_saved;
} SettingsStore;

void settings_store_load(SettingsStore *store);
bool settings_store_save(SettingsStore *store);
bool settings_store_save_candidate(SettingsStore *store, const Settings *settings);
void settings_store_capture(SettingsStore *store, PlayerStatus playback);
void settings_store_restore_playback(const SettingsStore *store, Player *player, uint32_t seed);
void settings_store_apply_hardware(const Settings *settings);
