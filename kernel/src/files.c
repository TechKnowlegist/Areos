// files.c - finding apps, and the other files AREOS came with.

#include "files.h"
#include "text.h"
#include "pmm.h"
#include "storage.h"

#define MAX_FILES 64

static struct file files[MAX_FILES];   // the apps (.arx)
static size_t count = 0;
static struct file others[MAX_FILES];  // everything else, like Doom's levels
static size_t other_count = 0;

// Does `name` end with ".arx"?
static bool is_app(const char *name) {
    size_t length = text_length(name);
    return length > 4 && text_equal_ignore_case(name + length - 4, ".arx");
}

// "/apps/hello.arx" -> "hello.arx"
static const char *base_name(const char *path) {
    const char *name = path;
    for (const char *c = path; *c != '\0'; c++) {
        if (*c == '/') {
            name = c + 1;
        }
    }
    return name;
}

void files_init(struct limine_module_response *modules) {
    if (modules == NULL) {
        return;
    }
    for (uint64_t i = 0; i < modules->module_count; i++) {
        struct limine_file *module = modules->modules[i];
        struct file f = { base_name(module->path), module->address, module->size };
        if (is_app(f.name)) {
            if (count < MAX_FILES) files[count++] = f;
        } else if (other_count < MAX_FILES) {
            others[other_count++] = f;
        }
    }
}

size_t files_count(void) {
    return count;
}

const struct file *files_get(size_t index) {
    return index < count ? &files[index] : NULL;
}

// True if `name` matches `file_name`, either exactly or without ".arx".
static bool name_matches(const char *name, const char *file_name) {
    if (text_equal_ignore_case(name, file_name)) {
        return true;
    }
    size_t length = text_length(name);
    size_t file_length = text_length(file_name);
    if (file_length != length + 4) {
        return false;
    }
    if (!text_equal_ignore_case(file_name + length, ".arx")) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        char a = name[i], b = file_name[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) {
            return false;
        }
    }
    return true;
}

// Bring an app in from the disk. Only the newest few are remembered: the
// shell needs at most the running app and the one it goes back to.
static const struct file *load_from_disk(const char *path) {
    static struct { struct file file; char path[PATH_MAX_LENGTH]; size_t pages; } loaded[3];
    static int next = 0;
    int64_t handle = storage_open(path, FILE_READ);
    if (handle < 0) return NULL;
    int64_t size = storage_size((int)handle);
    size_t pages = ((size_t)size + PAGE_SIZE - 1) / PAGE_SIZE;
    void *data = size > 0 ? pmm_alloc_pages(pages) : NULL;
    bool ok = data != NULL && storage_read((int)handle, data, (uint64_t)size) == size;
    storage_close((int)handle);
    if (!ok) {
        if (data != NULL) pmm_free_pages(data, pages);
        return NULL;
    }
    int slot = next;
    next = (next + 1) % 3;
    if (loaded[slot].pages > 0) pmm_free_pages((void *)loaded[slot].file.data, loaded[slot].pages);
    size_t i = 0;
    for (; path[i] != '\0' && i < PATH_MAX_LENGTH - 1; i++) loaded[slot].path[i] = path[i];
    loaded[slot].path[i] = '\0';
    loaded[slot].pages = pages;
    loaded[slot].file = (struct file){ base_name(loaded[slot].path), data, (size_t)size };
    return &loaded[slot].file;
}

const struct file *files_find_on_disc(const char *name) {
    for (size_t i = 0; i < other_count; i++) {
        if (text_equal_ignore_case(name, others[i].name)) return &others[i];
    }
    return NULL;
}

const struct file *files_find(const char *name) {
    if (name[0] == '/') {
        return is_app(name) ? load_from_disk(name) : NULL;
    }
    for (size_t i = 0; i < count; i++) {
        if (name_matches(name, files[i].name)) {
            return &files[i];
        }
    }
    return NULL;
}
