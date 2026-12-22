// string.h - the few standard functions FatFs needs, for the AREOS kernel.
#ifndef AREOS_FATFS_STRING_H
#define AREOS_FATFS_STRING_H
#include "../memory.h"
static inline char *strchr(const char *text, int c) {
    for (;; text++) {
        if (*text == (char)c) return (char *)text;
        if (*text == '\0') return 0;
    }
}
#endif
