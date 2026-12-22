// storage.h - files and folders on the disk.
//
// The disk uses FAT32, the same system USB sticks use, so other computers
// can read it too. The hard part is done by FatFs (the fatfs folder), a small
// open source library; this file is how the rest of AREOS uses it.
//
// Paths look like "/Documents/Shopping.txt". Files that came with AREOS on
// its disc can be read (not changed) as "disc:/name".

#ifndef AREOS_STORAGE_H
#define AREOS_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

#define PATH_MAX_LENGTH 512

enum storage_state {
    STORAGE_NONE,        // no disk
    STORAGE_READY,
    STORAGE_NEW,         // ready, and we just set up an empty disk
    STORAGE_STRANGE,     // there's something on it we don't understand: left alone
};

// The answers to file calls: 0 or more is fine, these are not.
#define FILE_ERROR_FAILED     (-1)
#define FILE_ERROR_NOT_FOUND  (-2)
#define FILE_ERROR_EXISTS     (-3)
#define FILE_ERROR_FULL       (-4)
#define FILE_ERROR_NO_DISK    (-5)
#define FILE_ERROR_NOT_EMPTY  (-6)
#define FILE_ERROR_BAD_NAME   (-7)

#define FILE_READ     0      // must exist
#define FILE_REPLACE  1      // start again from empty (or make a new one)
#define FILE_UPDATE   2      // keep what's there (or make a new one)

// KEEP IN SYNC with apps/include/areos.h.
struct file_info {
    char name[256];
    uint64_t size;
    uint16_t year;
    uint8_t month, day, hour, minute;
    uint8_t is_folder;
    uint8_t unused;
};

struct disk_info {
    uint64_t total, free;    // in bytes
    uint32_t state;          // enum storage_state
    uint32_t unused;
};

enum storage_state storage_init(void);

int64_t storage_open(const char *path, int mode);                 // a handle
int64_t storage_read(int handle, void *to, uint64_t length);      // bytes read (0 at the end)
int64_t storage_write(int handle, const void *from, uint64_t length);
int64_t storage_seek(int handle, uint64_t offset);
int64_t storage_size(int handle);
int64_t storage_close(int handle);
void storage_close_all(void);                                     // when a program ends

int64_t storage_folder_open(const char *path);                    // a handle
int64_t storage_folder_next(int handle, struct file_info *out);   // 1, or 0 when finished

int64_t storage_make_folder(const char *path);
int64_t storage_remove(const char *path);                         // a file or an empty folder
int64_t storage_rename(const char *from, const char *to);         // moves, too
void storage_disk_info(struct disk_info *out);

#endif
