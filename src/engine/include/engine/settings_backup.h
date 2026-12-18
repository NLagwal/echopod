#pragma once
#include <stdbool.h>
extern const char SETTINGS_BACKUP_PATH[];
enum {
    SETTINGS_BACKUP_FILE_BYTES = 8192
};
bool settings_backup_save(void);
bool settings_backup_restore(void);
bool settings_backup_present(void);
