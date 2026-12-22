// disk.h - the disk (a "virtio" disk, which QEMU provides).
//
// A disk is one long row of 512-byte "sectors". This driver only moves
// sectors; storage.c turns them into files and folders.

#ifndef AREOS_DISK_H
#define AREOS_DISK_H

#include <stdbool.h>
#include <stdint.h>

#define SECTOR_SIZE 512

// Find and start the disk. False if there isn't one.
bool disk_start(void);
uint64_t disk_sectors(void);          // how big it is

bool disk_read_sectors(uint64_t first, uint32_t count, void *to);
bool disk_write_sectors(uint64_t first, uint32_t count, const void *from);
bool disk_save_now(void);             // make sure everything written is really kept

#endif
