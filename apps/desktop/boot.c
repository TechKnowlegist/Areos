// boot.c - the end of the start-up animation.
//
// The kernel has been showing a gleaming planet while everything loaded. The
// desktop carries on with the same planet, lets the gleam finish, and then the
// planet flares and the desktop opens out from behind it.

#include "desktop.h"
#include "../../kernel/src/splash_art.h"

#define FLARE_MS 260
#define OPEN_MS  720

static int root64(int64_t n) {
    int64_t low = 0, high = 4096;
    while (low < high) {
        int64_t middle = (low + high + 1) / 2;
        if (middle * middle <= n) low = middle; else high = middle - 1;
    }
    return (int)low;
}

static void show(void) {
    areos_graphics_draw(screen.pixels, (uint32_t)screen.width, (uint32_t)screen.height);
}

// The planet at a moment in time, flaring towards white by `flare` (0-255).
static void draw_planet(int left, int top, uint64_t ms, int flare) {
    static uint32_t row[SPLASH_W];
    for (int y = 0; y < SPLASH_H; y++) {
        if (top + y < 0 || top + y >= screen.height) continue;
        splash_row(row, y, ms);
        uint32_t *to = screen.pixels + (size_t)(top + y) * (size_t)screen.width;
        for (int x = 0; x < SPLASH_W; x++) {
            if (left + x < 0 || left + x >= screen.width) continue;
            uint32_t dot = row[x];
            if (flare > 0) dot = splash_mix(dot, 0xFFFFFF, flare * (splash_shine[y * SPLASH_W + x] + splash_glow[y * SPLASH_W + x]) / 255);
            to[left + x] = dot;
        }
    }
}

void boot_finish(const struct gui_canvas *desktop) {
    int left = (screen.width - SPLASH_W) / 2, top = (screen.height - SPLASH_H) / 2;
    int cx = left + SPLASH_PLANET_X, cy = top + SPLASH_PLANET_Y;
    splash_prepare();
    gui_fill(&screen, 0, 0, screen.width, screen.height, SPLASH_BACKGROUND);

    // Let the gleam that's crossing now finish. If we came in between two, wait for the next.
    uint64_t start = areos_time_ms();
    uint64_t end = start - start % SPLASH_CYCLE_MS + SPLASH_GLEAM_MS;
    if (start + 250 > end) end += SPLASH_CYCLE_MS;
    uint64_t now;
    while ((now = areos_time_ms()) < end) {
        draw_planet(left, top, now, 0);
        show();
        areos_sleep_ms(8);
    }
    // The planet flares up...
    while ((now = areos_time_ms()) < end + FLARE_MS) {
        int t = (int)(now - end) * 255 / FLARE_MS;
        draw_planet(left, top, end, t * t / 255);
        show();
        areos_sleep_ms(4);
    }
    // ...and the desktop opens out from it, behind a ring of light.
    end += FLARE_MS;
    int far_x = cx > screen.width - cx ? cx : screen.width - cx, far_y = cy > screen.height - cy ? cy : screen.height - cy;
    int farthest = root64((int64_t)far_x * far_x + (int64_t)far_y * far_y) + 60;
    static uint32_t planet[SPLASH_W * SPLASH_H];
    draw_planet(left, top, end - FLARE_MS, 255);
    for (int y = 0; y < SPLASH_H; y++) {
        for (int x = 0; x < SPLASH_W; x++) planet[y * SPLASH_W + x] = screen.pixels[(size_t)(top + y) * (size_t)screen.width + (size_t)(left + x)];
    }
    while ((now = areos_time_ms()) < end + OPEN_MS) {
        int t = (int)(now - end) * 1000 / OPEN_MS;
        int eased = t * t / 1000 * (3000 - 2 * t) / 1000;       // slow, fast, slow
        int radius = eased * farthest / 1000, light = 60 - eased * 25 / 1000;
        int fade = 255 - eased * 255 / 1000;                    // the ring of light dims as it grows
        for (int y = 0; y < screen.height; y++) {
            int dy = y - cy;
            int inner = radius - light > 0 ? radius - light : 0;
            int64_t in2 = (int64_t)inner * inner - (int64_t)dy * dy, out2 = (int64_t)radius * radius - (int64_t)dy * dy;
            int in = in2 > 0 ? root64(in2) : -1, out = out2 > 0 ? root64(out2) : -1;
            uint32_t *to = screen.pixels + (size_t)y * (size_t)screen.width;
            const uint32_t *from = desktop->pixels + (size_t)y * (size_t)screen.width;
            const uint32_t *art = y >= top && y < top + SPLASH_H ? planet + (size_t)(y - top) * SPLASH_W : NULL;
            for (int x = 0; x < screen.width; x++) {
                int dx = x < cx ? cx - x : x - cx;
                if (dx <= in) { to[x] = from[x]; continue; }                  // inside: the desktop
                if (dx > out) {                                               // outside: still dark
                    to[x] = art != NULL && x >= left && x < left + SPLASH_W ? art[x - left] : SPLASH_BACKGROUND;
                    continue;
                }
                int from_edge = radius - root64((int64_t)dx * dx + (int64_t)dy * dy);
                int bright = from_edge < 6 ? from_edge * 42 : 255 - (from_edge - 6) * 255 / light;
                if (bright < 0) bright = 0;
                to[x] = splash_mix(from[x], from_edge < 12 ? 0xE8FFF6 : 0x3DFF9A, bright * fade / 255);
            }
        }
        show();
        areos_sleep_ms(2);
    }
}
