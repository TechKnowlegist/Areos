// storage.c - files and folders on the disk.

#include <stddef.h>
#include "storage.h"
#include "disk.h"
#include "files.h"
#include "heap.h"
#include "memory.h"
#include "rtc.h"
#include "text.h"
#include "fatfs/ff.h"
#include "fatfs/diskio.h"

static FATFS file_system;
static enum storage_state state = STORAGE_NONE;

// ---- What FatFs needs from us ----

DSTATUS disk_initialize(BYTE drive) { return drive == 0 ? 0 : STA_NOINIT; }
DSTATUS disk_status(BYTE drive)     { return drive == 0 ? 0 : STA_NOINIT; }

DRESULT disk_read(BYTE drive, BYTE *to, LBA_t sector, UINT count) {
    (void)drive;
    return disk_read_sectors(sector, count, to) ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE drive, const BYTE *from, LBA_t sector, UINT count) {
    (void)drive;
    return disk_write_sectors(sector, count, from) ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE drive, BYTE command, void *buffer) {
    (void)drive;
    switch (command) {
    case CTRL_SYNC:        return disk_save_now() ? RES_OK : RES_ERROR;
    case GET_SECTOR_COUNT: *(LBA_t *)buffer = (LBA_t)disk_sectors(); return RES_OK;
    case GET_BLOCK_SIZE:   *(DWORD *)buffer = 8; return RES_OK;
    default:               return RES_PARERR;
    }
}

// The time, packed the way FAT likes it.
DWORD get_fattime(void) {
    struct date_time t = rtc_now();
    uint32_t year = t.year >= 1980 ? t.year - 1980u : 0;
    return year << 25 | (uint32_t)t.month << 21 | (uint32_t)t.day << 16
         | (uint32_t)t.hour << 11 | (uint32_t)t.minute << 5 | (uint32_t)t.second >> 1;
}

// ---- Starting up ----

// Is there nothing at all at the start of the disk? Only then is it safe to
// set it up ourselves: anything else might be somebody's files.
static bool disk_is_blank(void) {
    static uint8_t sector[SECTOR_SIZE];
    for (uint64_t s = 0; s < 2048 && s < disk_sectors(); s++) {
        if (!disk_read_sectors(s, 1, sector)) return false;
        for (int i = 0; i < SECTOR_SIZE; i++) {
            if (sector[i] != 0) return false;
        }
    }
    return true;
}

enum storage_state storage_init(void) {
    if (!disk_start()) {
        return state = STORAGE_NONE;
    }
    if (f_mount(&file_system, "", 1) == FR_OK) {
        return state = STORAGE_READY;
    }
    if (!disk_is_blank()) {
        return state = STORAGE_STRANGE;
    }
    static uint8_t work[4096];
    MKFS_PARM how = { .fmt = FM_ANY & ~FM_EXFAT, .n_fat = 2 };
    if (f_mkfs("", &how, work, sizeof(work)) != FR_OK || f_mount(&file_system, "", 1) != FR_OK) {
        return state = STORAGE_STRANGE;
    }
    f_setlabel("AREOS");
    return state = STORAGE_NEW;
}

static bool ready(void) {
    return state == STORAGE_READY || state == STORAGE_NEW;
}

static int64_t error_for(FRESULT result) {
    switch (result) {
    case FR_OK:            return 0;
    case FR_NO_FILE:
    case FR_NO_PATH:       return FILE_ERROR_NOT_FOUND;
    case FR_INVALID_NAME:  return FILE_ERROR_BAD_NAME;
    case FR_EXIST:         return FILE_ERROR_EXISTS;
    case FR_DENIED:        return FILE_ERROR_FULL;
    default:               return FILE_ERROR_FAILED;
    }
}

// ---- Open files ----

enum handle_kind { UNUSED, DISK_FILE, DISC_FILE, FOLDER };

#define HANDLES 32
static struct {
    enum handle_kind kind;
    FIL file;
    DIR folder;
    const struct file *disc;
    uint64_t position;
} handles[HANDLES];

static int free_handle(void) {
    for (int i = 0; i < HANDLES; i++) {
        if (handles[i].kind == UNUSED) return i;
    }
    return -1;
}

static bool is(int handle, enum handle_kind kind) {
    return handle >= 0 && handle < HANDLES && handles[handle].kind == kind;
}

int64_t storage_open(const char *path, int mode) {
    int h = free_handle();
    if (h < 0) return FILE_ERROR_FAILED;

    if (path[0] == 'd' && path[1] == 'i' && path[2] == 's' && path[3] == 'c' && path[4] == ':' && path[5] == '/') {
        const struct file *f = files_find_on_disc(path + 6);
        if (f == NULL || mode != FILE_READ) return FILE_ERROR_NOT_FOUND;
        handles[h].kind = DISC_FILE;
        handles[h].disc = f;
        handles[h].position = 0;
        return h;
    }
    if (!ready()) return FILE_ERROR_NO_DISK;
    BYTE how = mode == FILE_READ ? FA_READ
             : mode == FILE_REPLACE ? FA_READ | FA_WRITE | FA_CREATE_ALWAYS
             : FA_READ | FA_WRITE | FA_OPEN_ALWAYS;
    FRESULT result = f_open(&handles[h].file, path, how);
    if (result != FR_OK) return error_for(result);
    handles[h].kind = DISK_FILE;
    return h;
}

int64_t storage_read(int h, void *to, uint64_t length) {
    if (is(h, DISC_FILE)) {
        uint64_t left = handles[h].disc->size - handles[h].position;
        if (length > left) length = left;
        memcpy(to, (const uint8_t *)handles[h].disc->data + handles[h].position, length);
        handles[h].position += length;
        return (int64_t)length;
    }
    if (!is(h, DISK_FILE)) return FILE_ERROR_FAILED;
    UINT got = 0;
    if (f_read(&handles[h].file, to, (UINT)length, &got) != FR_OK) return FILE_ERROR_FAILED;
    return got;
}

int64_t storage_write(int h, const void *from, uint64_t length) {
    if (!is(h, DISK_FILE)) return FILE_ERROR_FAILED;
    UINT done = 0;
    if (f_write(&handles[h].file, from, (UINT)length, &done) != FR_OK) return FILE_ERROR_FAILED;
    return done < length ? FILE_ERROR_FULL : (int64_t)done;
}

int64_t storage_seek(int h, uint64_t offset) {
    if (is(h, DISC_FILE)) {
        handles[h].position = offset < handles[h].disc->size ? offset : handles[h].disc->size;
        return 0;
    }
    if (!is(h, DISK_FILE)) return FILE_ERROR_FAILED;
    return error_for(f_lseek(&handles[h].file, (FSIZE_t)offset));
}

int64_t storage_size(int h) {
    if (is(h, DISC_FILE)) return (int64_t)handles[h].disc->size;
    if (!is(h, DISK_FILE)) return FILE_ERROR_FAILED;
    return (int64_t)f_size(&handles[h].file);
}

int64_t storage_close(int h) {
    if (h < 0 || h >= HANDLES || handles[h].kind == UNUSED) return FILE_ERROR_FAILED;
    FRESULT result = FR_OK;
    if (handles[h].kind == DISK_FILE) result = f_close(&handles[h].file);
    if (handles[h].kind == FOLDER) result = f_closedir(&handles[h].folder);
    handles[h].kind = UNUSED;
    return error_for(result);
}

void storage_close_all(void) {
    for (int i = 0; i < HANDLES; i++) {
        if (handles[i].kind != UNUSED) storage_close(i);
    }
}

// ---- Folders ----

int64_t storage_folder_open(const char *path) {
    if (!ready()) return FILE_ERROR_NO_DISK;
    int h = free_handle();
    if (h < 0) return FILE_ERROR_FAILED;
    FRESULT result = f_opendir(&handles[h].folder, path);
    if (result != FR_OK) return error_for(result);
    handles[h].kind = FOLDER;
    return h;
}

int64_t storage_folder_next(int h, struct file_info *out) {
    if (!is(h, FOLDER)) return FILE_ERROR_FAILED;
    static FILINFO info;
    if (f_readdir(&handles[h].folder, &info) != FR_OK) return FILE_ERROR_FAILED;
    if (info.fname[0] == '\0') return 0;
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < 255 && info.fname[i] != '\0'; i++) out->name[i] = info.fname[i];
    out->size = info.fsize;
    out->year = (uint16_t)(1980 + (info.fdate >> 9));
    out->month = (info.fdate >> 5) & 15;
    out->day = info.fdate & 31;
    out->hour = (uint8_t)(info.ftime >> 11);
    out->minute = (info.ftime >> 5) & 63;
    out->is_folder = (info.fattrib & AM_DIR) != 0;
    return 1;
}

int64_t storage_make_folder(const char *path) {
    if (!ready()) return FILE_ERROR_NO_DISK;
    return error_for(f_mkdir(path));
}

int64_t storage_remove(const char *path) {
    if (!ready()) return FILE_ERROR_NO_DISK;
    FRESULT result = f_unlink(path);
    return result == FR_DENIED ? FILE_ERROR_NOT_EMPTY : error_for(result);
}

int64_t storage_rename(const char *from, const char *to) {
    if (!ready()) return FILE_ERROR_NO_DISK;
    return error_for(f_rename(from, to));
}

void storage_disk_info(struct disk_info *out) {
    memset(out, 0, sizeof(*out));
    out->state = state;
    if (!ready()) return;
    DWORD free_clusters = 0;
    FATFS *fs;
    if (f_getfree("", &free_clusters, &fs) != FR_OK) return;
    uint64_t cluster = (uint64_t)fs->csize * SECTOR_SIZE;
    out->total = (uint64_t)(fs->n_fatent - 2) * cluster;
    out->free = (uint64_t)free_clusters * cluster;
}
