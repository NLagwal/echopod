#include "device/fat.h"
#include "exfat.h"
#include "fat_create.h"
#include "fat_layout.h"
#include <stddef.h>
#include <string.h>
#define FAT32_CLUSTER_MASK 0x0FFFFFFFu
enum {
    FIRST_CLUSTER = 2,
    ENTRY_SIZE = 32,
    ENTRY_DELETED = 0xE5,
    IN_USE_MASK = 0x7F,
    BITS_PER_BYTE = 8,
    BITS_PER_SECTOR = FAT_SECTOR_SIZE * BITS_PER_BYTE,
    INFO_STRUCT_OFFSET = 484,
    INFO_FREE_OFFSET = 488,
    INFO_NEXT_OFFSET = 492,
    ENTRY_END = 0x00,
    ENTRY_BITMAP = 0x81,
    MAXIMUM_DIRECTORY_ENTRIES = 0x100000
};
static const uint32_t INFO_UNKNOWN = 0xFFFFFFFFu;
static const uint32_t INFO_LEAD_SIGNATURE = 0x41615252u;
static const uint32_t INFO_STRUCT_SIGNATURE = 0x61417272u;
static void put_u32(uint8_t *bytes, uint32_t value)
{
    for (int index = 0; index < 4; index++) {
        bytes[index] = (uint8_t)(value >> (8 * index));
    }
}
static bool valid_cluster(const FatVolume *volume, uint32_t cluster)
{
    return cluster >= FIRST_CLUSTER && cluster < volume->cluster_count + FIRST_CLUSTER;
}
static bool split_path(const char *path, char *parent, const char **name, size_t *length)
{
    const char *slash = NULL;
    const char *end = path;
    for (; *end != '\0'; end++) {
        if (*end == '/') {
            slash = end;
        }
    }
    if (slash == NULL) {
        return false;
    }
    size_t parent_length = (size_t)(slash - path);
    *name = slash + 1;
    *length = (size_t)(end - *name);
    if (parent_length >= FAT_PARENT_CAPACITY || *length == 0) {
        return false;
    }
    memcpy(parent, path, parent_length);
    parent[parent_length] = '\0';
    return true;
}
static bool locate_path(FatVolume *volume, const char *path, FatFile *directory,
                        FatLocatedEntry *where)
{
    char parent[FAT_PARENT_CAPACITY];
    const char *name = NULL;
    size_t length = 0;
    FatDirCursor cursor;
    FatFile found;
    if (!split_path(path, parent, &name, &length) || !fat_open_directory(volume, parent, &cursor)) {
        return false;
    }
    *directory = cursor.directory;
    return fat_locate_entry(volume, directory, name, length, &found, where) && !where->directory;
}
static bool mark_entry(FatVolume *volume, FatFile *directory, uint32_t index, bool exfat)
{
    const uint8_t *entry = fat_read_entry(volume, directory, index);
    if (entry == NULL) {
        return false;
    }
    uint8_t marker = exfat ? (uint8_t)(entry[0] & IN_USE_MASK) : ENTRY_DELETED;
    uint32_t offset = index * ENTRY_SIZE;
    uint32_t lba = 0;
    return fat_file_sector(volume, directory, offset / FAT_SECTOR_SIZE, &lba) &&
           fat_update_bytes(volume, lba, offset % FAT_SECTOR_SIZE, &marker, 1);
}
static bool mark_entries(FatVolume *volume, FatFile *directory, const FatLocatedEntry *where)
{
    bool exfat = volume->type == FAT_TYPE_EXFAT;
    for (uint32_t step = 0; step < where->count; step++) {
        uint32_t index = exfat ? where->index + step : where->index + where->count - 1 - step;
        if (!mark_entry(volume, directory, index, exfat)) {
            return false;
        }
    }
    return true;
}
static bool fat_chain_next(FatVolume *volume, uint32_t cluster, uint32_t *next)
{
    uint32_t size = volume->type == FAT_TYPE_16 ? 2 : 4;
    uint32_t offset = cluster * size;
    if (!fat_read_sector(volume, volume->fat_start + offset / FAT_SECTOR_SIZE)) {
        return false;
    }
    const uint8_t *bytes = fat_cached_sector(volume) + offset % FAT_SECTOR_SIZE;
    uint32_t value =
        volume->type == FAT_TYPE_16
            ? fat_le16(bytes)
            : fat_le32(bytes) & (volume->type == FAT_TYPE_32 ? FAT32_CLUSTER_MASK : UINT32_MAX);
    *next = value;
    return valid_cluster(volume, value);
}
static bool clear_fat_entry(FatVolume *volume, uint32_t cluster)
{
    uint32_t size = volume->type == FAT_TYPE_16 ? 2 : 4;
    uint32_t offset = cluster * size;
    uint32_t sector_index = offset / FAT_SECTOR_SIZE;
    uint32_t within = offset % FAT_SECTOR_SIZE;
    for (uint32_t copy = 0; copy < volume->fat_count; copy++) {
        uint32_t lba = volume->fat_start + copy * volume->fat_sectors + sector_index;
        uint8_t *sector = fat_sector_for_update(volume, lba);
        if (sector == NULL) {
            return false;
        }
        if (volume->type == FAT_TYPE_16) {
            sector[within] = 0;
            sector[within + 1] = 0;
        } else {
            uint8_t top = volume->type == FAT_TYPE_32 ? (uint8_t)(sector[within + 3] & 0xF0) : 0;
            sector[within] = 0;
            sector[within + 1] = 0;
            sector[within + 2] = 0;
            sector[within + 3] = top;
        }
        if (!fat_commit_sector(volume, lba)) {
            return false;
        }
    }
    volume->fat_sector_valid = false;
    return true;
}
static bool release_info(FatVolume *volume, uint32_t first, uint32_t freed)
{
    if (volume->info_sector == 0) {
        return true;
    }
    uint8_t *sector = fat_sector_for_update(volume, volume->info_sector);
    if (sector == NULL) {
        return false;
    }
    if (fat_le32(sector) != INFO_LEAD_SIGNATURE ||
        fat_le32(sector + INFO_STRUCT_OFFSET) != INFO_STRUCT_SIGNATURE) {
        return true;
    }
    uint32_t free_count = fat_le32(sector + INFO_FREE_OFFSET);
    if (free_count != INFO_UNKNOWN) {
        put_u32(sector + INFO_FREE_OFFSET, free_count + freed);
    }
    put_u32(sector + INFO_NEXT_OFFSET, first);
    return fat_commit_sector(volume, volume->info_sector);
}
static bool release_fat_chain(FatVolume *volume, const FatLocatedEntry *where)
{
    uint32_t cluster = where->first_cluster;
    uint32_t freed = 0;
    while (valid_cluster(volume, cluster) && freed <= volume->cluster_count) {
        uint32_t next = 0;
        bool chained = fat_chain_next(volume, cluster, &next);
        if (!clear_fat_entry(volume, cluster)) {
            return false;
        }
        freed++;
        if (!chained) {
            break;
        }
        cluster = next;
    }
    if (volume->free_hint > where->first_cluster) {
        volume->free_hint = where->first_cluster;
    }
    return release_info(volume, where->first_cluster, freed);
}
static bool find_bitmap(FatVolume *volume, FatFile *bitmap)
{
    FatFile root = fat_root_directory(volume);
    for (uint32_t index = 0; index < MAXIMUM_DIRECTORY_ENTRIES; index++) {
        const uint8_t *entry = fat_read_entry(volume, &root, index);
        if (entry == NULL || entry[0] == ENTRY_END) {
            return false;
        }
        if (entry[0] == ENTRY_BITMAP && (entry[1] & 1) == 0) {
            *bitmap =
                (FatFile){.first_cluster = fat_le32(entry + 20), .size = fat_le32(entry + 24)};
            return bitmap->size >= (volume->cluster_count + BITS_PER_BYTE - 1) / BITS_PER_BYTE;
        }
    }
    return false;
}
static bool mark_clusters_free(FatVolume *volume, FatFile *bitmap, uint32_t first, uint32_t count)
{
    uint32_t bit = first - FIRST_CLUSTER;
    uint32_t end = bit + count;
    while (bit < end) {
        uint32_t lba = 0;
        if (!fat_file_sector(volume, bitmap, bit / BITS_PER_SECTOR, &lba)) {
            return false;
        }
        uint8_t *sector = fat_sector_for_update(volume, lba);
        if (sector == NULL) {
            return false;
        }
        do {
            uint8_t mask = (uint8_t)(1u << (bit % BITS_PER_BYTE));
            sector[(bit % BITS_PER_SECTOR) / BITS_PER_BYTE] &= (uint8_t)~mask;
            bit++;
        } while (bit < end && bit % BITS_PER_SECTOR != 0);
        if (!fat_commit_sector(volume, lba)) {
            return false;
        }
    }
    return true;
}
static bool release_exfat(FatVolume *volume, const FatLocatedEntry *where)
{
    uint32_t cluster_bytes = (uint32_t)FAT_SECTOR_SIZE << volume->cluster_shift;
    uint32_t clusters = where->length == 0 ? 0 : (where->length - 1) / cluster_bytes + 1;
    if (clusters == 0) {
        return true;
    }
    FatFile bitmap;
    if (!find_bitmap(volume, &bitmap)) {
        return false;
    }
    if (where->contiguous) {
        return mark_clusters_free(volume, &bitmap, where->first_cluster, clusters);
    }
    uint32_t cluster = where->first_cluster;
    uint32_t run_first = cluster;
    uint32_t run_length = 0;
    for (uint32_t index = 0; index < clusters; index++) {
        if (!valid_cluster(volume, cluster)) {
            return false;
        }
        if (run_length > 0 && cluster != run_first + run_length) {
            if (!mark_clusters_free(volume, &bitmap, run_first, run_length)) {
                return false;
            }
            run_length = 0;
        }
        run_first = run_length == 0 ? cluster : run_first;
        run_length++;
        if (index + 1 < clusters) {
            uint32_t next = 0;
            if (!fat_chain_next(volume, cluster, &next)) {
                return false;
            }
            cluster = next;
        }
    }
    return mark_clusters_free(volume, &bitmap, run_first, run_length);
}
bool fat_delete(FatVolume *volume, const char *path)
{
    FatFile directory;
    FatLocatedEntry where;
    if (volume->device.write == NULL || !locate_path(volume, path, &directory, &where)) {
        return false;
    }
    volume->parent_valid = false;
    volume->parent_named = false;
    if (!mark_entries(volume, &directory, &where)) {
        return false;
    }
    if (volume->type == FAT_TYPE_EXFAT) {
        return release_exfat(volume, &where);
    }
    if (where.first_cluster < FIRST_CLUSTER) {
        return true;
    }
    return release_fat_chain(volume, &where);
}
