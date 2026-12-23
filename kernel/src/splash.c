// splash.c - the start-up screen: a planet that gleams while AREOS loads.
//
// The timer draws it, so it keeps moving whatever else is going on. When the
// desktop is ready it takes over from here (see graphics_start).

#include <stddef.h>
#include "splash.h"
#include "splash_art.h"
#include "console.h"
#include "timer.h"

#define FRAME_MS 33

static struct limine_framebuffer *screen;
static bool showing = false;

static void draw(uint64_t ms) {
    uint32_t row[SPLASH_W];
    uint64_t left = (screen->width - SPLASH_W) / 2, top = (screen->height - SPLASH_H) / 2;
    for (int y = 0; y < SPLASH_H; y++) {
        splash_row(row, y, ms);
        uint32_t *to = (uint32_t *)((uint8_t *)screen->address + (top + (uint64_t)y) * screen->pitch) + left;
        for (int x = 0; x < SPLASH_W; x++) to[x] = row[x];
    }
}

void splash_start(struct limine_framebuffer *framebuffer) {
    // Only on screens that store colours the usual way (nearly all of them do).
    if (framebuffer->red_mask_shift != 16 || framebuffer->green_mask_shift != 8 || framebuffer->blue_mask_shift != 0
        || framebuffer->width < SPLASH_W || framebuffer->height < SPLASH_H) return;
    screen = framebuffer;
    console_pause_screen(true);    // text still goes to the terminal and the voice
    for (uint64_t y = 0; y < screen->height; y++) {
        uint32_t *to = (uint32_t *)((uint8_t *)screen->address + y * screen->pitch);
        for (uint64_t x = 0; x < screen->width; x++) to[x] = SPLASH_BACKGROUND;
    }
    splash_prepare();
    draw(0);
    showing = true;
}

void splash_tick(void) {
    static uint64_t last = 0;
    if (!showing) return;
    uint64_t now = timer_ms();
    if (now - last < FRAME_MS) return;
    last = now;
    draw(now);
}

bool splash_showing(void) { return showing; }

void splash_stop(void) { showing = false; }
