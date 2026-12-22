// files.h - finding apps, and the other files AREOS came with.
//
// The bootloader loads the apps on the disc into memory at boot (Limine calls
// them "modules"), and this list remembers where each one is. Apps on the
// disk are loaded when they're needed. For ordinary files, see storage.h.

#ifndef AREOS_FILES_H
#define AREOS_FILES_H

#include <stddef.h>
#include <limine.h>

struct file {
    const char *name;   // like "hello.arx"
    const void *data;
    size_t size;
};

void files_init(struct limine_module_response *modules);

size_t files_count(void);
const struct file *files_get(size_t index);

// Find an app by name. "hello" also finds "hello.arx", and a full path like
// "/Apps/game.arx" finds one on the disk. NULL if none.
const struct file *files_find(const char *name);

// A file on the disc that isn't an app, by name. NULL if none.
const struct file *files_find_on_disc(const char *name);

#endif
