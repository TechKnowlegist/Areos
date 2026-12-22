// wad_areos.c - reading Doom's game file (.wad).
//
// The whole file is loaded once, so the game never waits for the disk.

#include <stdlib.h>
#include <string.h>
#include "areos.h"
#include "w_file.h"
#include "z_zone.h"

extern wad_file_class_t stdc_wad_file;   // the name the engine knows us by

static wad_file_t *open_wad(char *path) {
    int handle = areos_file_open(path, AREOS_FILE_READ);
    if (handle < 0) return NULL;
    int64_t size = areos_file_size(handle);
    byte *data = size > 0 ? areos_more_memory((size_t)size) : NULL;
    int64_t have = 0;
    while (data != NULL && have < size) {
        int64_t part = size - have > 1 << 20 ? 1 << 20 : size - have;
        int64_t got = areos_file_read(handle, data + have, (uint64_t)part);
        if (got <= 0) break;
        have += got;
    }
    areos_file_close(handle);
    if (data == NULL || have != size) return NULL;
    wad_file_t *wad = Z_Malloc(sizeof(*wad), PU_STATIC, 0);
    wad->file_class = &stdc_wad_file;
    wad->mapped = data;
    wad->length = (unsigned int)size;
    return wad;
}

static void close_wad(wad_file_t *wad) { Z_Free(wad); }

static size_t read_wad(wad_file_t *wad, unsigned int offset, void *to, size_t length) {
    if (offset >= wad->length) return 0;
    if (length > wad->length - offset) length = wad->length - offset;
    memcpy(to, wad->mapped + offset, length);
    return length;
}

wad_file_class_t stdc_wad_file = { open_wad, close_wad, read_wad };
