#include "engine/settings_backup.h"
#include "core/hash.h"
#include "engine/bluetooth_store.h"
#include "engine/clock_store.h"
#include "engine/equalizer_store.h"
#include "engine/favorites_store.h"
#include "engine/folders_store.h"
#include "engine/player.h"
#include "engine/settings_store.h"
#include "engine/spoken_store.h"
#include "hal/bluetooth.h"
#include "hal/storage.h"
#include "library/favorites.h"
#include "library/music_folders.h"
#include "playback/bookmarks.h"
#include "playback/resume_state.h"
#include "playback/up_next.h"
#include "settings/settings.h"
#include "sound/equalizer_file.h"
#include <stddef.h>
#include <string.h>
const char SETTINGS_BACKUP_PATH[] = "/.echo/backup.bin";
enum {
    HEADER_BYTES = 16,
    CHUNK_BYTES = 256,
    BACKUP_VERSION = 1,
    ENTRY_COUNT = 11,
    BLUETOOTH_RECORD_BYTES = 5 +
        BLUETOOTH_STORE_DEVICES * (HAL_BLUETOOTH_ADDRESS_SIZE + HAL_BLUETOOTH_NAME_CAPACITY),
    THEME_RECORD_BYTES = 28
};
typedef struct BackupEntry {
    const char *path;
    uint32_t bytes;
} BackupEntry;
static const BackupEntry ENTRIES[ENTRY_COUNT] = {
    {SETTINGS_STORE_PATH, SETTINGS_FILE_SIZE},
    {SETTINGS_BUTTONS_PATH, SETTINGS_BUTTONS_FILE_SIZE},
    {EQUALIZER_STORE_PATH, EQUALIZER_FILE_SIZE},
    {FAVORITES_STORE_PATH, FAVORITES_FILE_CAPACITY},
    {FOLDERS_STORE_PATH, MUSIC_FOLDERS_FILE_BYTES},
    {SPOKEN_STORE_PATH, BOOKMARKS_FILE_CAPACITY},
    {BLUETOOTH_STORE_PATH, BLUETOOTH_RECORD_BYTES},
    {CLOCK_RECORD_PATH, CLOCK_RECORD_BYTES},
    {PLAYER_RESUME_PATH, RESUME_STATE_SIZE},
    {PLAYER_UP_NEXT_PATH, UP_NEXT_STATE_SIZE},
    {"/.echo/theme.bin", THEME_RECORD_BYTES},
};
static uint32_t total_bytes(void)
{
    uint32_t bytes = 0;
    for (int index = 0; index < ENTRY_COUNT; index++) {
        bytes += ENTRIES[index].bytes;
    }
    return bytes;
}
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
static void build_header(uint8_t *header, uint32_t checksum)
{
    memset(header, 0, HEADER_BYTES);
    header[0] = 'E';
    header[1] = 'M';
    header[2] = 'B';
    header[3] = 'K';
    header[4] = BACKUP_VERSION;
    header[5] = ENTRY_COUNT;
    put_u32(header + 8, checksum);
    put_u32(header + 12, total_bytes());
}
static bool header_valid(const uint8_t *header)
{
    return header[0] == 'E' && header[1] == 'M' && header[2] == 'B' && header[3] == 'K' &&
           header[4] == BACKUP_VERSION && header[5] == ENTRY_COUNT && header[6] == 0 &&
           header[7] == 0 && get_u32(header + 12) == total_bytes();
}
static bool hash_body(HalFile file, uint32_t *checksum)
{
    uint32_t hash = HASH_START;
    uint32_t body = total_bytes();
    for (uint32_t offset = 0; offset < body; offset += CHUNK_BYTES) {
        uint8_t chunk[CHUNK_BYTES];
        uint32_t length = body - offset < CHUNK_BYTES ? body - offset : CHUNK_BYTES;
        if (!hal_file_read(file, HEADER_BYTES + offset, chunk, length)) {
            return false;
        }
        hash = hash_update(hash, chunk, length);
    }
    *checksum = hash;
    return true;
}
bool settings_backup_present(void)
{
    HalFile file;
    uint8_t header[HEADER_BYTES];
    if (!hal_file_open(&file, SETTINGS_BACKUP_PATH)) {
        return false;
    }
    bool read = file.size >= HEADER_BYTES && hal_file_read(file, 0, header, sizeof header);
    hal_file_close(&file);
    return read && header_valid(header);
}
bool settings_backup_save(void)
{
    HalReserveResult reserved = hal_file_reserve(SETTINGS_BACKUP_PATH, SETTINGS_BACKUP_FILE_BYTES);
    if (reserved != HAL_RESERVE_EXISTS && reserved != HAL_RESERVE_CREATED) {
        return false;
    }
    uint8_t invalid[4] = {0};
    if (!hal_file_write_at(SETTINGS_BACKUP_PATH, 0, invalid, sizeof invalid)) {
        return false;
    }
    uint32_t hash = HASH_START;
    uint32_t body = 0;
    for (int entry = 0; entry < ENTRY_COUNT; entry++) {
        const BackupEntry *item = &ENTRIES[entry];
        HalFile file;
        bool open = hal_file_open(&file, item->path);
        uint32_t file_size = open ? file.size : 0;
        for (uint32_t offset = 0; offset < item->bytes; offset += CHUNK_BYTES) {
            uint8_t chunk[CHUNK_BYTES];
            uint32_t length =
                item->bytes - offset < CHUNK_BYTES ? item->bytes - offset : CHUNK_BYTES;
            memset(chunk, 0, length);
            if (open && offset < file_size) {
                uint32_t want = length < file_size - offset ? length : file_size - offset;
                if (!hal_file_read(file, offset, chunk, want)) {
                    hal_file_close(&file);
                    return false;
                }
            }
            hash = hash_update(hash, chunk, length);
            if (!hal_file_write_at(SETTINGS_BACKUP_PATH, HEADER_BYTES + body + offset, chunk,
                                   length)) {
                if (open) {
                    hal_file_close(&file);
                }
                return false;
            }
        }
        if (open) {
            hal_file_close(&file);
        }
        body += item->bytes;
    }
    uint8_t header[HEADER_BYTES];
    build_header(header, hash);
    return hal_file_write_at(SETTINGS_BACKUP_PATH, 0, header, sizeof header);
}
bool settings_backup_restore(void)
{
    HalFile backup;
    if (!hal_file_open(&backup, SETTINGS_BACKUP_PATH)) {
        return false;
    }
    uint8_t header[HEADER_BYTES];
    if (backup.size < HEADER_BYTES || !hal_file_read(backup, 0, header, sizeof header) ||
        !header_valid(header)) {
        hal_file_close(&backup);
        return false;
    }
    uint32_t checksum = 0;
    if (!hash_body(backup, &checksum) || checksum != get_u32(header + 8)) {
        hal_file_close(&backup);
        return false;
    }
    bool ok = true;
    uint32_t body = 0;
    for (int entry = 0; ok && entry < ENTRY_COUNT; entry++) {
        const BackupEntry *item = &ENTRIES[entry];
        HalReserveResult reserved = hal_file_reserve(item->path, item->bytes);
        if (reserved != HAL_RESERVE_EXISTS && reserved != HAL_RESERVE_CREATED) {
            ok = false;
            break;
        }
        for (uint32_t offset = 0; ok && offset < item->bytes; offset += CHUNK_BYTES) {
            uint8_t chunk[CHUNK_BYTES];
            uint32_t length =
                item->bytes - offset < CHUNK_BYTES ? item->bytes - offset : CHUNK_BYTES;
            ok = hal_file_read(backup, HEADER_BYTES + body + offset, chunk, length) &&
                 hal_file_write_at(item->path, offset, chunk, length);
        }
        body += item->bytes;
    }
    hal_file_close(&backup);
    return ok;
}
