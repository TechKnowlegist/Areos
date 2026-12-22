// screen.h - choosing the screen size on QEMU's ARM machine.

#ifndef AREOS_SCREEN_H
#define AREOS_SCREEN_H

#include <stddef.h>
#include <stdint.h>
#include <limine.h>

// Switch to a bigger screen and describe it in *screen. If this machine
// can't, *screen is left alone (and the bootloader's screen stays).
void screen_choose_size(struct limine_framebuffer *screen, uint32_t width, uint32_t height);

// Treat the screen as ordinary fast memory (see vmm.c).
void vmm_map_screen_as_memory(void *address, size_t bytes);

#endif
