// newer_doom.h - the music player comes from a newer version of Chocolate
// Doom than the engine. These are the few names it expects.
#ifndef NEWER_DOOM_H
#define NEWER_DOOM_H
#define PACKED_STRUCT(...) struct __VA_ARGS__ __attribute__((packed))
#define PRINTF_ATTR(a, b)
typedef enum { opl_doom1_1_666, opl_doom2_1_666, opl_doom_1_9 } opl_driver_ver_t;
#define SDL_SwapBE16(x) __builtin_bswap16(x)
#define SDL_SwapBE32(x) __builtin_bswap32(x)
#define I_Realloc(p, size) realloc(p, size)
#endif
