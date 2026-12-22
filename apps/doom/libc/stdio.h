// The C library Doom sees on AREOS (see areos_libc.c).
#ifndef DOOM_STDIO_H
#define DOOM_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
typedef struct areos_file FILE;
extern FILE *stdin, *stdout, *stderr;
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
FILE *fopen(const char *path, const char *mode);
int fclose(FILE *f);
size_t fread(void *to, size_t size, size_t count, FILE *f);
size_t fwrite(const void *from, size_t size, size_t count, FILE *f);
int fseek(FILE *f, long offset, int from);
long ftell(FILE *f);
int feof(FILE *f);
int fflush(FILE *f);
int fgetc(FILE *f);
char *fgets(char *to, int size, FILE *f);
int fputs(const char *text, FILE *f);
int fputc(int c, FILE *f);
int remove(const char *path);
int rename(const char *from, const char *to);
int printf(const char *format, ...);
int puts(const char *text);
int putchar(int c);
int fprintf(FILE *f, const char *format, ...);
int vfprintf(FILE *f, const char *format, va_list args);
int snprintf(char *to, size_t size, const char *format, ...);
int sprintf(char *to, const char *format, ...);
int vsnprintf(char *to, size_t size, const char *format, va_list args);
int sscanf(const char *s, const char *format, ...);
#endif
