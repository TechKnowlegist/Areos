#ifndef DOOM_STDLIB_H
#define DOOM_STDLIB_H
#include <stddef.h>
void *malloc(size_t size);
void *calloc(size_t count, size_t size);
void *realloc(void *p, size_t size);
void free(void *p);
int abs(int x);
int atoi(const char *s);
double atof(const char *s);
long strtol(const char *s, char **end, int base);
void qsort(void *base, size_t count, size_t size, int (*compare)(const void *, const void *));
char *getenv(const char *name);
int system(const char *command);
int atexit(void (*f)(void));
_Noreturn void abort(void);
_Noreturn void exit(int status);
#endif
