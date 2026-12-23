// splash_art.h - the planet you see while AREOS starts.
//
// Used twice: the kernel shows it while everything loads (splash.c), and the
// desktop carries on from exactly the same picture, then opens up out of it
// (apps/desktop/boot.c). Both go by the same clock, so you can't see the join.
//
// The picture is worked out once, in layers. After that, each new frame only has
// to move the gleam along, which is quick.

#ifndef SPLASH_ART_H
#define SPLASH_ART_H

#include <stdint.h>
#include "splash_letters.h"

#define SPLASH_W 380
#define SPLASH_H 300
#define SPLASH_BACKGROUND 0x05080D
#define SPLASH_PLANET_X 190          // the planet's middle
#define SPLASH_PLANET_Y 116
#define SPLASH_PLANET_R 74
#define SPLASH_CYCLE_MS 1800         // from one gleam to the next
#define SPLASH_GLEAM_MS 1000         // how long a gleam takes to cross

static uint32_t splash_base[SPLASH_W * SPLASH_H];    // the picture without its gleam
static uint8_t splash_shine[SPLASH_W * SPLASH_H];    // how much each dot can gleam
static uint8_t splash_glow[SPLASH_W * SPLASH_H];     // the soft light around the planet

static uint32_t splash_mix(uint32_t a, uint32_t b, int amount) {     // 0: a, 255: b
    if (amount <= 0) return a;
    if (amount >= 255) return b;
    uint32_t t = (uint32_t)amount, s = 255 - t;
    uint32_t red = ((a >> 16 & 255) * s + (b >> 16 & 255) * t) / 255;
    uint32_t green = ((a >> 8 & 255) * s + (b >> 8 & 255) * t) / 255;
    uint32_t blue = ((a & 255) * s + (b & 255) * t) / 255;
    return red << 16 | green << 8 | blue;
}

static int splash_root(int n) {
    int root = 0;
    for (int bit = 1 << 14; bit > 0; bit >>= 1) {
        if ((root + bit) * (root + bit) <= n) root += bit;
    }
    return root;
}

// The colour of the planet at (dx, dy) from its middle: a ball, green at the top
// and blue at the bottom, with cloudy stripes, lit from the top left.
static uint32_t splash_planet(int dx, int dy) {
    const int r = SPLASH_PLANET_R;
    int up = r * r - dx * dx - dy * dy;
    int dz = up > 0 ? splash_root(up) : 0;                 // how far it bulges towards us
    int light = (-dx * 52 - dy * 62 + dz * 62) / r + 30;   // -70 to about 130
    if (light < 0) light = 0;
    // Stripes bend with the ball and lean the same way as the ring.
    int across = dy * 966 / 1000 + dx * 259 / 1000;
    int stripe = (across * 5 + dz + 4000) % 97;
    stripe = stripe < 48 ? stripe : 97 - stripe;           // up and down, 0 to 48
    uint32_t color = splash_mix(0x3DFF9A, 0x2F9BFF, (dy + r) * 255 / (2 * r));
    color = splash_mix(color, 0x0E6E7A, stripe * 2);
    color = splash_mix(0x031018, color, 40 + light * 215 / 105);
    int highlight = light - 92;
    return highlight > 0 ? splash_mix(color, 0xFFFFFF, highlight * 3) : color;
}

__attribute__((unused)) static void splash_prepare(void) {
    for (int y = 0; y < SPLASH_H; y++) {
        for (int x = 0; x < SPLASH_W; x++) {
            int at = y * SPLASH_W + x;
            int dx = x - SPLASH_PLANET_X, dy = y - SPLASH_PLANET_Y, d2 = dx * dx + dy * dy;
            uint32_t color = SPLASH_BACKGROUND;
            int glow = 0, shine = 0;
            const int reach = SPLASH_PLANET_R * 7 / 4;
            if (d2 < reach * reach && d2 > SPLASH_PLANET_R * SPLASH_PLANET_R / 2) {
                int out = splash_root(d2) - SPLASH_PLANET_R, room = reach - SPLASH_PLANET_R;
                if (out < 0) out = 0;
                glow = (room - out) * (room - out) * 90 / (room * room);
            }
            // Look at 9 places inside each dot, so the edges come out smooth.
            int planet = 0, back = 0, front = 0;
            uint32_t ring_color = 0;
            if (dx > -165 && dx < 165 && dy > -85 && dy < 85) {
                for (int k = 0; k < 9; k++) {
                    int px = dx * 3 + k % 3 - 1, py = dy * 3 + k / 3 - 1;      // thirds of a dot
                    if (px * px + py * py <= 9 * SPLASH_PLANET_R * SPLASH_PLANET_R) planet++;
                    // The ring is a circle seen from the side, tilted.
                    int u = (px * 966 - py * 259) / 1000, v = (px * 259 + py * 966) / 1000 * 9 / 2;
                    int ring = u * u + v * v;
                    if (ring < 9 * 102 * 102 || ring > 9 * 150 * 150) continue;
                    if (ring > 9 * 128 * 128 && ring < 9 * 133 * 133) continue;    // the gap in it
                    if (v > 0) front++; else back++;
                    ring_color = splash_mix(0x9FE8D8, 0xE8F6FF, ring / 9 * 255 / (150 * 150));
                    if (ring < 9 * 116 * 116) ring_color = splash_mix(ring_color, SPLASH_BACKGROUND, 90);
                }
            }
            if (back > 0) color = splash_mix(color, ring_color, back * 200 / 9);
            if (planet > 0) color = splash_mix(color, splash_planet(dx, dy), planet * 255 / 9);
            if (front > 0) color = splash_mix(color, ring_color, front * 235 / 9);
            shine = (front > planet ? front : planet) > back ? (front > planet ? front : planet) : back;
            shine = shine * 255 / 9;
            // The name underneath.
            int wx = x - (SPLASH_W - SPLASH_WORD_W) / 2, wy = y - 244;
            if (wx >= 0 && wy >= 0 && wx < SPLASH_WORD_W && wy < SPLASH_WORD_H) {
                int letter = splash_word[wy * SPLASH_WORD_W + wx];
                color = splash_mix(color, 0xC3D3DB, letter);
                if (letter > shine) shine = letter;
            }
            splash_base[at] = color;
            splash_shine[at] = (uint8_t)shine;
            splash_glow[at] = (uint8_t)(planet == 9 ? 0 : glow);
        }
    }
}

// Work out one row of the picture at a moment in time (in milliseconds).
__attribute__((unused)) static void splash_row(uint32_t *out, int y, uint64_t ms) {
    int moment = (int)(ms % SPLASH_CYCLE_MS);
    // The gleam: a slanted band that sweeps from left to right.
    int middle = moment * (SPLASH_W + 260) / SPLASH_GLEAM_MS - 40;
    // The glow breathes, brightest just after the gleam has passed the planet.
    int breath = moment < SPLASH_CYCLE_MS / 2 ? moment : SPLASH_CYCLE_MS - moment;
    int strength = 120 + breath * 135 / (SPLASH_CYCLE_MS / 2);
    const int at = y * SPLASH_W;
    for (int x = 0; x < SPLASH_W; x++) {
        uint32_t color = splash_base[at + x];
        if (splash_glow[at + x]) color = splash_mix(color, 0x3DFF9A, splash_glow[at + x] * strength / 255);
        if (splash_shine[at + x]) {
            int away = x + y / 2 - middle;
            if (away < 0) away = -away;
            if (away < 46) color = splash_mix(color, 0xFFFFFF, (46 - away) * (46 - away) * 215 / (46 * 46) * splash_shine[at + x] / 255);
        }
        out[x] = color;
    }
}

#endif
