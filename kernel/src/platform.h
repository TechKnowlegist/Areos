// platform.h - things every machine has, but each kind does its own way.
//
// The PC versions are in src/arch/x86_64/platform.c, the ARM ones in
// src/arch/aarch64/platform.c.

#ifndef AREOS_PLATFORM_H
#define AREOS_PLATFORM_H

// Learn what's in this machine. Runs once memory works, before interrupts.
void platform_init(void);

// Improve on the screen the bootloader gave us, if this machine can.
struct limine_framebuffer;
void platform_screen_init(struct limine_framebuffer *screen);

// Start the keyboard and mouse. Runs after the clock, with interrupts off.
void platform_input_init(void);

// The power switch. These may take a moment, or not work at all: they return.
void platform_power_off(void);
void platform_restart(void);

#endif
