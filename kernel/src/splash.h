// splash.h - the start-up screen (see splash.c).

#ifndef AREOS_SPLASH_H
#define AREOS_SPLASH_H

#include <stdbool.h>
#include <limine.h>

void splash_start(struct limine_framebuffer *framebuffer);
void splash_tick(void);       // called by the timer
bool splash_showing(void);
void splash_stop(void);       // stop drawing; the last picture stays on the screen

#endif
