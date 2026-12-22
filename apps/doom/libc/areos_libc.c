// areos_libc.c - the piece of the C library Doom needs, on top of AREOS.
//
// Files: reading goes straight to AREOS. Writing collects everything in
// memory and saves it in one go when the file is closed. If there is no
// disk, files are kept in memory until Doom is closed, so saved games still
// work for as long as you play.

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "areos.h"

int errno;

// ---- Files in memory ----

struct memory_file {
    char path[256];
    char *data;
    size_t size;
    struct memory_file *next;
};
static struct memory_file *memory_files;

static struct memory_file *find_memory(const char *path) {
    for (struct memory_file *m = memory_files; m != NULL; m = m->next) {
        if (strcmp(m->path, path) == 0) return m;
    }
    return NULL;
}

static bool only_in_memory(const char *path) {
    return strncmp(path, "/tmp/", 5) == 0;
}

struct areos_file {
    int handle;                    // for reading from the disk, or -1
    struct memory_file *memory;    // for reading from memory
    bool writing;
    char path[256];
    char *data;                    // what's been written so far
    size_t size, room;
    size_t position;
    bool at_end;
};

static FILE out_file, err_file;
FILE *stdin = NULL, *stdout = &out_file, *stderr = &err_file;

FILE *fopen(const char *path, const char *mode) {
    FILE *f = calloc(1, sizeof(FILE));
    if (f == NULL) return NULL;
    f->handle = -1;
    strncpy(f->path, path, sizeof(f->path) - 1);
    if (mode[0] == 'w' || mode[0] == 'a') {
        f->writing = true;
        return f;
    }
    f->memory = find_memory(path);
    if (f->memory == NULL) {
        f->handle = only_in_memory(path) ? -1 : areos_file_open(path, AREOS_FILE_READ);
        if (f->handle < 0) {
            free(f);
            errno = ENOENT;
            return NULL;
        }
    }
    return f;
}

static void keep_in_memory(FILE *f) {
    struct memory_file *m = find_memory(f->path);
    if (m == NULL) {
        m = calloc(1, sizeof(*m));
        if (m == NULL) return;
        strcpy(m->path, f->path);
        m->next = memory_files;
        memory_files = m;
    }
    free(m->data);
    m->data = f->data;
    m->size = f->size;
    f->data = NULL;
}

int fclose(FILE *f) {
    int result = 0;
    if (f->writing) {
        int handle = only_in_memory(f->path) ? -1 : areos_file_open(f->path, AREOS_FILE_REPLACE);
        if (handle >= 0) {
            if (f->size > 0 && areos_file_write(handle, f->data, f->size) != (int64_t)f->size) result = EOF;
            if (areos_file_close(handle) < 0) result = EOF;
        } else {
            keep_in_memory(f);
        }
        free(f->data);
    } else if (f->handle >= 0) {
        areos_file_close(f->handle);
    }
    free(f);
    return result;
}

size_t fread(void *to, size_t size, size_t count, FILE *f) {
    size_t wanted = size * count;
    if (wanted == 0 || f->writing) return 0;
    int64_t got;
    if (f->memory != NULL) {
        got = (int64_t)(f->memory->size > f->position ? f->memory->size - f->position : 0);
        if ((size_t)got > wanted) got = (int64_t)wanted;
        memcpy(to, f->memory->data + f->position, (size_t)got);
    } else {
        got = areos_file_read(f->handle, to, wanted);
        if (got < 0) got = 0;
    }
    f->position += (size_t)got;
    if ((size_t)got < wanted) f->at_end = true;
    return (size_t)got / size;
}

size_t fwrite(const void *from, size_t size, size_t count, FILE *f) {
    if (f == stdout || f == stderr) return count;
    size_t bytes = size * count;
    if (!f->writing) return 0;
    if (f->position + bytes > f->room) {
        size_t room = (f->position + bytes) * 2 + 1024;
        char *bigger = realloc(f->data, room);
        if (bigger == NULL) return 0;
        f->data = bigger;
        f->room = room;
    }
    memcpy(f->data + f->position, from, bytes);
    f->position += bytes;
    if (f->position > f->size) f->size = f->position;
    return count;
}

int fseek(FILE *f, long offset, int from) {
    long size = f->writing ? (long)f->size : f->memory ? (long)f->memory->size : (long)areos_file_size(f->handle);
    long to = from == SEEK_SET ? offset : from == SEEK_CUR ? (long)f->position + offset : size + offset;
    if (to < 0) return -1;
    f->position = (size_t)to;
    f->at_end = false;
    if (f->handle >= 0) areos_file_seek(f->handle, (uint64_t)to);
    return 0;
}

long ftell(FILE *f) { return (long)f->position; }
int feof(FILE *f) { return f->at_end; }
int fflush(FILE *f) { (void)f; return 0; }

int fgetc(FILE *f) {
    unsigned char c;
    return fread(&c, 1, 1, f) == 1 ? c : EOF;
}

char *fgets(char *to, int size, FILE *f) {
    int n = 0;
    while (n < size - 1) {
        int c = fgetc(f);
        if (c == EOF) break;
        to[n++] = (char)c;
        if (c == '\n') break;
    }
    to[n] = '\0';
    return n > 0 ? to : NULL;
}

int remove(const char *path) {
    struct memory_file *m = find_memory(path);
    if (m != NULL) {
        m->path[0] = '\0';       // nothing can find it now; its memory goes when Doom ends
        return 0;
    }
    return areos_file_remove(path) < 0 ? -1 : 0;
}

int rename(const char *from, const char *to) {
    struct memory_file *m = find_memory(from);
    if (m != NULL) {
        remove(to);
        strncpy(m->path, to, sizeof(m->path) - 1);
        return 0;
    }
    return areos_file_rename(from, to) < 0 ? -1 : 0;
}

int mkdir(const char *path, int mode) {
    (void)mode;
    return areos_folder_make(path) < 0 ? -1 : 0;
}

// ---- Printing ----
// Doom chats a lot while starting. That would all be read out loud, so
// ordinary messages go nowhere; only errors are shown.

int printf(const char *format, ...) { (void)format; return 0; }
int puts(const char *text) { (void)text; return 0; }
int putchar(int c) { return c; }

int vfprintf(FILE *f, const char *format, va_list args) {
    char text[1024];
    int n = vsnprintf(text, sizeof(text), format, args);
    if (f == stderr) areos_print(text);
    else if (f != stdout) fwrite(text, 1, strlen(text), f);
    return n;
}

int fprintf(FILE *f, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vfprintf(f, format, args);
    va_end(args);
    return n;
}

int fputs(const char *text, FILE *f) { return fprintf(f, "%s", text); }
int fputc(int c, FILE *f) { char ch = (char)c; fwrite(&ch, 1, 1, f); return c; }

// ---- Text ----

int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
int tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isprint(int c) { return c >= 32 && c < 127; }

int strncasecmp(const char *a, const char *b, size_t n) {
    for (; n > 0; a++, b++, n--) {
        int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
        if (d != 0 || *a == '\0') return d;
    }
    return 0;
}
int strcasecmp(const char *a, const char *b) { return strncasecmp(a, b, (size_t)-1); }

int atoi(const char *s) { return (int)strtol(s, NULL, 10); }

double atof(const char *s) {
    while (isspace(*s)) s++;
    double sign = *s == '-' ? -1 : 1;
    if (*s == '-' || *s == '+') s++;
    double value = 0, step = 0.1;
    for (; isdigit(*s); s++) value = value * 10 + (*s - '0');
    if (*s == '.') for (s++; isdigit(*s); s++, step /= 10) value += (*s - '0') * step;
    return sign * value;
}

// Doom only scans single whole numbers: " %d", " 0x%x", " 0%o" and the like.
int sscanf(const char *s, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int found = 0;
    for (; *format != '\0'; format++) {
        if (isspace(*format)) {
            while (isspace(*s)) s++;
        } else if (*format == '%') {
            format++;
            int base = *format == 'x' ? 16 : *format == 'o' ? 8 : 10;
            char *end;
            long value = strtol(s, &end, base);
            if (end == s) break;
            *va_arg(args, int *) = (int)value;
            found++;
            s = end;
        } else if (*format != *s++) {
            break;
        }
    }
    va_end(args);
    return found;
}

// ---- The rest ----

char *getenv(const char *name) { (void)name; return NULL; }
int system(const char *command) { (void)command; return -1; }

static void (*at_exit[16])(void);
static int at_exit_count = 0;
int atexit(void (*f)(void)) {
    if (at_exit_count == 16) return -1;
    at_exit[at_exit_count++] = f;
    return 0;
}

void exit(int status) {
    while (at_exit_count > 0) at_exit[--at_exit_count]();
    areos_exit(status);
}
void abort(void) { areos_exit(134); }

// The JavaScript library's code we share asks for this name.
void js_host_log(const char *text, size_t length) { (void)text; (void)length; }

// ---- Maths ----

double fabs(double x) { return x < 0 ? -x : x; }
double floor(double x) {
    if (x > 4503599627370496.0 || x < -4503599627370496.0) return x;   // already whole
    double whole = (double)(int64_t)x;
    return whole > x ? whole - 1 : whole;
}
