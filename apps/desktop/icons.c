// icons.c - the little pictures for apps and buttons.
//
// Each icon is a rounded colored tile with a simple picture on it, built
// from rectangles, circles and lines, so it looks sharp at any size.
// Sizes below are written as fractions of `s` (the icon's size).

#include "desktop.h"
#include "../../kernel/src/splash_art.h"

void *malloc(size_t size);
void free(void *p);

#define WHITE 0xFFFFFF

// Fill a triangle (used for the rocket and the warning sign).
static void triangle(struct gui_canvas *c, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color) {
    // Sort the corners top to bottom.
    if (y1 < y0) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y2 < y0) { int t = x0; x0 = x2; x2 = t; t = y0; y0 = y2; y2 = t; }
    if (y2 < y1) { int t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    for (int y = y0; y <= y2; y++) {
        // Where the long edge (0 to 2) and the short edges cross this row.
        int xa = y2 == y0 ? x0 : x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        int xb;
        if (y < y1) xb = y1 == y0 ? x0 : x0 + (x1 - x0) * (y - y0) / (y1 - y0);
        else        xb = y2 == y1 ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        if (xa > xb) { int t = xa; xa = xb; xb = t; }
        gui_fill(c, xa, y, xb - xa + 1, 1, color);
    }
}

// The rounded tile behind each picture: lighter at the top, darker at the bottom.
static void tile(struct gui_canvas *c, int x, int y, int s, uint32_t color) {
    int radius = s * 23 / 100;
    uint32_t top = gui_blend(color, WHITE, 52), bottom = gui_blend(color, 0x000000, 46);
    for (int row = 0; row < s; row++) {
        int inset = 0, from_edge = row < radius ? radius - row : (row >= s - radius ? row - (s - radius) + 1 : 0);
        while (inset < radius && (radius - inset) * (radius - inset) + from_edge * from_edge > radius * radius && from_edge > 0) inset++;
        gui_fill(c, x + inset, y + row, s - inset * 2, 1, gui_blend(top, bottom, row * 255 / s));
    }
}

// 16 points around a circle (cos and sin times 1000), for rings and gears.
static const int circle_x[16] = { 1000, 924, 707, 383, 0, -383, -707, -924, -1000, -924, -707, -383, 0, 383, 707, 924 };
static const int circle_y[16] = { 0, 383, 707, 924, 1000, 924, 707, 383, 0, -383, -707, -924, -1000, -924, -707, -383 };

// A ring with a piece missing: at the top, or at the top right.
static void open_ring(struct gui_canvas *c, int cx, int cy, int r, int thickness, bool top_right, uint32_t color) {
    int inner = r - thickness;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            int d = dx * dx + dy * dy;
            if (d > r * r || d < inner * inner) continue;
            if (top_right ? (dx > 0 && dy < 0 && -dy * 10 < dx * 14 && dx * 10 < -dy * 40) : (dy < 0 && (dx < 0 ? -dx : dx) * 10 < -dy * 7)) continue;
            gui_fill(c, cx + dx, cy + dy, 1, 1, color);
        }
    }
}

static void draw_gear(struct gui_canvas *c, int cx, int cy, int r, uint32_t color, uint32_t hole) {
    for (int i = 0; i < 16; i += 2) {  // 8 teeth
        int tx = cx + circle_x[i] * r / 1000, ty = cy + circle_y[i] * r / 1000;
        gui_circle(c, tx, ty, r / 4 + 1, color);
    }
    gui_circle(c, cx, cy, r * 4 / 5, color);
    gui_circle(c, cx, cy, r / 3, hole);
}

// The AREOS planet, the same one as on the start-up screen.
static void draw_logo(struct gui_canvas *c, int x, int y, int s) {
    // The start-up planet has a ring 150 dots from its middle; fit that into the icon.
    for (int row = 0; row < s; row++) {
        for (int col = 0; col < s; col++) {
            int dx = (col * 2 - s) * 158 / s, dy = (row * 2 - s) * 158 / s;
            int u = (dx * 966 - dy * 259) / 1000, v = (dx * 259 + dy * 966) / 1000 * 4;
            int ring = u * u + v * v;
            bool on_ring = ring > 108 * 108 && ring < 152 * 152;
            // A little bigger than on the start-up screen, so it reads well when it's tiny.
            int px = dx * 74 / 88, py = dy * 74 / 88;
            bool on_planet = px * px + py * py <= 74 * 74;
            if (on_ring && (v > 0 || !on_planet)) gui_fill(c, x + col, y + row, 1, 1, 0xDDF3EE);
            else if (on_planet) gui_fill(c, x + col, y + row, 1, 1, splash_planet(px, py));
        }
    }
}

static void icon_paint(struct gui_canvas *c, enum icon_kind kind, int x, int y, int s) {
    int cx = x + s / 2, cy = y + s / 2;
    int line = s / 16 + 1;
    switch (kind) {
    case ICON_LOGO:
        draw_logo(c, x, y, s);
        break;

    case ICON_SETTINGS:
        tile(c, x, y, s, 0x4A5C6A);
        draw_gear(c, cx, cy, s * 3 / 10, 0xE6F2EE, 0x4A5C6A);
        break;

    case ICON_ABOUT:
        tile(c, x, y, s, 0x1B9E6A);
        gui_circle(c, cx, y + s * 27 / 100, s / 12 + 1, WHITE);
        gui_rounded(c, cx - s / 12, y + s * 40 / 100, s / 6, s * 38 / 100, s / 16, WHITE);
        break;

    case ICON_TERMINAL:
        tile(c, x, y, s, 0x1B2733);
        gui_line(c, x + s * 25 / 100, y + s * 35 / 100, x + s * 42 / 100, y + s / 2, line + 1, 0x3DFF9A);
        gui_line(c, x + s * 42 / 100, y + s / 2, x + s * 25 / 100, y + s * 65 / 100, line + 1, 0x3DFF9A);
        gui_fill(c, x + s * 50 / 100, y + s * 63 / 100, s / 4, line + 1, 0x3DFF9A);
        break;

    case ICON_CALCULATOR:
        tile(c, x, y, s, 0xE07B39);
        gui_rounded(c, x + s / 5, y + s / 6, s * 3 / 5, s / 5, s / 20, 0xFFF4E8);   // display
        for (int row = 0; row < 3; row++) {
            for (int col = 0; col < 3; col++) {
                gui_rounded(c, x + s / 5 + col * s / 5 + s / 40, y + s * 45 / 100 + row * s / 7,
                            s / 7, s / 10, s / 30, WHITE);
            }
        }
        break;

    case ICON_FILES:
        tile(c, x, y, s, 0x2F6FB5);
        gui_rounded(c, x + s / 6, y + s * 26 / 100, s * 30 / 100, s / 8, s / 30, 0xD9A92B);
        gui_rounded(c, x + s / 6, y + s * 34 / 100, s * 2 / 3, s * 44 / 100, s / 16, 0xF2C94C);
        gui_fill(c, x + s / 6 + s / 20, y + s * 34 / 100 + s / 12, s * 2 / 3 - s / 10, line, 0xFFE9A0);
        break;

    case ICON_NOTES:
        tile(c, x, y, s, 0xF2C94C);
        gui_rounded(c, x + s / 5, y + s / 6, s * 3 / 5, s * 2 / 3, s / 16, 0xFFFBEA);
        for (int i = 0; i < 4; i++) {
            gui_fill(c, x + s * 28 / 100, y + s * 32 / 100 + i * s / 8, s * 44 / 100 - (i == 3 ? s / 6 : 0),
                     line, 0xB08A20);
        }
        break;

    case ICON_STARFIELD:
        tile(c, x, y, s, 0x101C3A);
        gui_circle(c, cx, cy, s / 14 + 1, 0x4FC3F7);
        gui_circle(c, x + s / 4, y + s / 3, s / 24 + 1, 0x3DFF9A);
        gui_circle(c, x + s * 7 / 10, y + s / 4, s / 30 + 1, WHITE);
        gui_circle(c, x + s * 3 / 10, y + s * 3 / 4, s / 30 + 1, WHITE);
        gui_circle(c, x + s * 3 / 4, y + s * 7 / 10, s / 20 + 1, 0x3DFF9A);
        gui_line(c, cx, cy, x + s * 85 / 100, y + s * 85 / 100, line, 0x4FC3F7);
        break;

    case ICON_DOOM:
        // A crosshair on a fiery background.
        tile(c, x, y, s, 0x5A1212);
        gui_ring(c, cx, cy, s * 28 / 100, line + 1, 0xFFB347);
        gui_fill(c, cx - line / 2, y + s / 8, line + 1, s / 4, 0xFF6B3D);
        gui_fill(c, cx - line / 2, y + s * 5 / 8, line + 1, s / 4, 0xFF6B3D);
        gui_fill(c, x + s / 8, cy - line / 2, s / 4, line + 1, 0xFF6B3D);
        gui_fill(c, x + s * 5 / 8, cy - line / 2, s / 4, line + 1, 0xFF6B3D);
        gui_circle(c, cx, cy, s / 24 + 1, WHITE);
        break;

    case ICON_PAINT:
        // A palette with blobs of paint, and a brush.
        tile(c, x, y, s, 0x15202B);
        gui_circle(c, cx, cy + s / 24, s * 32 / 100, 0xF3E3C3);
        gui_circle(c, cx + s / 8, cy + s / 6, s / 14 + 1, 0x15202B);
        gui_circle(c, cx - s / 6, cy + s / 7, s / 14 + 1, 0xFF4040);
        gui_circle(c, cx - s / 5, cy - s / 24, s / 14 + 1, 0x00D050);
        gui_circle(c, cx - s / 14, cy - s / 6, s / 14 + 1, 0x2060FF);
        gui_line(c, x + s * 84 / 100, y + s * 14 / 100, cx + s / 12, cy, line + 2, 0xB5743A);
        gui_circle(c, cx + s / 14, cy + s / 50, s / 16 + 1, 0xB040FF);
        break;

    case ICON_HELLO:
        tile(c, x, y, s, 0x2A78B0);
        gui_rounded(c, x + s / 6, y + s / 5, s * 2 / 3, s * 2 / 5, s / 8, WHITE);
        triangle(c, x + s * 30 / 100, y + s * 58 / 100, x + s * 45 / 100, y + s * 58 / 100,
                 x + s * 26 / 100, y + s * 76 / 100, WHITE);
        for (int i = 0; i < 3; i++) {
            gui_circle(c, x + s * 35 / 100 + i * s * 15 / 100, y + s * 40 / 100, s / 22 + 1, 0x2A78B0);
        }
        break;

    case ICON_COUNTDOWN:
        tile(c, x, y, s, 0x2B2F4A);
        triangle(c, cx, y + s / 7, cx - s / 8, y + s * 35 / 100, cx + s / 8, y + s * 35 / 100, 0xE6F2EE);
        gui_fill(c, cx - s / 8, y + s * 35 / 100, s / 4 + 1, s * 3 / 10, 0xE6F2EE);
        gui_circle(c, cx, y + s * 45 / 100, s / 16 + 1, 0x4FC3F7);
        triangle(c, cx - s / 8, y + s * 50 / 100, cx - s / 4, y + s * 68 / 100, cx - s / 8, y + s * 65 / 100, 0xD0643A);
        triangle(c, cx + s / 8, y + s * 50 / 100, cx + s / 4, y + s * 68 / 100, cx + s / 8, y + s * 65 / 100, 0xD0643A);
        triangle(c, cx - s / 12, y + s * 65 / 100, cx + s / 12, y + s * 65 / 100, cx, y + s * 86 / 100, 0xFFB347);
        break;

    case ICON_OOPS:
        tile(c, x, y, s, 0x3A2A1C);
        triangle(c, cx, y + s / 6, x + s / 6, y + s * 80 / 100, x + s * 5 / 6, y + s * 80 / 100, 0xFFB347);
        gui_fill(c, cx - line / 2 - 1, y + s * 38 / 100, line + 2, s / 4, 0x3A2A1C);
        gui_circle(c, cx, y + s * 70 / 100, line, 0x3A2A1C);
        break;

    case ICON_POWER:
        // A ring with a gap at the top, and a line through the gap.
        open_ring(c, cx, cy + s / 24, s * 34 / 100, s / 10, false, 0xFF6B6B);
        gui_rounded(c, cx - s / 20, y + s * 12 / 100, s / 10, s * 38 / 100, s / 20, 0xFF6B6B);
        break;

    case ICON_RESTART:
        // A ring with a gap, and an arrow head at one end.
        open_ring(c, cx, cy + s / 24, s * 34 / 100, s / 10, true, 0x4FC3F7);
        triangle(c, cx + s * 2 / 100, y + s * 4 / 100, cx + s * 2 / 100, y + s * 40 / 100, cx + s * 27 / 100, y + s * 22 / 100, 0x4FC3F7);
        break;

    case ICON_LOCK:
        gui_ring(c, cx, y + s * 38 / 100, s * 20 / 100, s * 8 / 100, 0xC9D6DE);
        gui_rounded(c, x + s * 22 / 100, y + s * 42 / 100, s * 56 / 100, s * 44 / 100, s / 12, 0xC9D6DE);
        gui_circle(c, cx, y + s * 61 / 100, s * 6 / 100, 0x33424E);
        gui_rounded(c, cx - s * 3 / 100, y + s * 62 / 100, s * 6 / 100, s * 13 / 100, s / 40, 0x33424E);
        break;

    case ICON_SEARCH:
        gui_ring(c, cx - s / 12, cy - s / 12, s * 27 / 100, s / 10, theme->text_dim);
        gui_line(c, cx + s * 11 / 100, cy + s * 11 / 100, cx + s * 33 / 100, cy + s * 33 / 100, s / 9, theme->text_dim);
        break;

    case ICON_BROWSER:
        // A globe: a blue ball with lines of latitude and longitude.
        tile(c, x, y, s, 0x1F5FA8);
        gui_circle(c, cx, cy, s * 3 / 10, 0x8FD3FF);
        gui_ring(c, cx, cy, s * 3 / 10, line, WHITE);
        gui_fill(c, cx - s * 3 / 10, cy - line / 2, s * 3 / 5, line, WHITE);
        gui_fill(c, cx - line / 2, cy - s * 3 / 10, line, s * 3 / 5, WHITE);
        gui_fill(c, cx - s / 4, cy - s * 15 / 100, s / 2, line > 1 ? line - 1 : 1, WHITE);
        gui_fill(c, cx - s / 4, cy + s * 15 / 100, s / 2, line > 1 ? line - 1 : 1, WHITE);
        gui_ring(c, cx, cy, s / 8, line > 1 ? line - 1 : 1, WHITE);
        break;
    case ICON_QUICK:
        // Two sliders: quick settings.
        gui_fill(c, x + s / 6, y + s / 3, s * 2 / 3, line, theme->text);
        gui_fill(c, x + s / 6, y + s * 2 / 3, s * 2 / 3, line, theme->text);
        gui_circle(c, x + s * 2 / 5, y + s / 3, s / 9 + 1, theme->accent);
        gui_circle(c, x + s * 2 / 3, y + s * 2 / 3, s / 9 + 1, theme->accent);
        break;
    case ICON_PROGRAM:
    default:
        tile(c, x, y, s, 0x2E5E8A);
        gui_rounded(c, x + s / 6, y + s / 5, s * 2 / 3, s * 3 / 5, s / 14, WHITE);
        gui_fill(c, x + s / 6, y + s / 5 + s / 14, s * 2 / 3, s / 8, 0x4FC3F7);
        break;
    }
}

// ---- Smooth icons ----
//
// Icons are painted four times too big, then shrunk, which smooths every edge.
// To know which parts are see-through, each is painted twice: on black and on
// white. Where the two match it's solid; where they differ, the background shows.
// The result is kept, since the same few icons are drawn over and over.

#define BIGGER 4
#define BIGGEST 120
#define KEPT 80

struct kept_icon { bool used; enum icon_kind kind; int size; uint32_t look; uint32_t *dots; };   // dots: 0xAARRGGBB
static struct kept_icon kept[KEPT];
static int next_kept = 0;
static uint32_t *on_black, *on_white;

static const struct kept_icon *smooth_icon(enum icon_kind kind, int size) {
    uint32_t look = theme->accent ^ theme->text * 3;      // some icons use the theme's colours
    for (int i = 0; i < KEPT; i++) {
        if (kept[i].used && kept[i].kind == kind && kept[i].size == size && kept[i].look == look) return &kept[i];
    }
    int big = size * BIGGER;
    if (on_black == NULL) {
        on_black = malloc(sizeof(uint32_t) * BIGGEST * BIGGEST * BIGGER * BIGGER);
        on_white = malloc(sizeof(uint32_t) * BIGGEST * BIGGEST * BIGGER * BIGGER);
    }
    uint32_t *dots = malloc(sizeof(uint32_t) * (size_t)size * (size_t)size);
    if (size > BIGGEST || on_black == NULL || on_white == NULL || dots == NULL) { free(dots); return NULL; }
    struct gui_canvas black = { on_black, big, big }, bright = { on_white, big, big };
    gui_fill(&black, 0, 0, big, big, 0x000000);
    gui_fill(&bright, 0, 0, big, big, WHITE);
    icon_paint(&black, kind, 0, 0, big);
    icon_paint(&bright, kind, 0, 0, big);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int r = 0, g = 0, b = 0, solid = 0;
            for (int k = 0; k < BIGGER * BIGGER; k++) {
                size_t at = (size_t)(y * BIGGER + k / BIGGER) * (size_t)big + (size_t)(x * BIGGER + k % BIGGER);
                uint32_t p = on_black[at], q = on_white[at];
                r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255;
                solid += 255 - (int)((q >> 8 & 255) - (p >> 8 & 255));
            }
            if (solid <= 0) { dots[y * size + x] = 0; continue; }
            // The colours were dimmed by the see-through parts: brighten them back up.
            r = r * 255 / solid; g = g * 255 / solid; b = b * 255 / solid;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            dots[y * size + x] = (uint32_t)(solid / (BIGGER * BIGGER)) << 24 | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
        }
    }
    struct kept_icon *k = &kept[next_kept];
    next_kept = (next_kept + 1) % KEPT;
    free(k->dots);
    *k = (struct kept_icon){ true, kind, size, look, dots };
    return k;
}

void icon_draw(struct gui_canvas *c, enum icon_kind kind, int x, int y, int size) {
    const struct kept_icon *icon = smooth_icon(kind, size);
    if (icon == NULL) { icon_paint(c, kind, x, y, size); return; }
    for (int row = 0; row < size; row++) {
        if (y + row < 0 || y + row >= c->height) continue;
        uint32_t *to = c->pixels + (size_t)(y + row) * (size_t)c->width;
        for (int col = 0; col < size; col++) {
            uint32_t dot = icon->dots[row * size + col];
            if (dot >> 24 == 0 || x + col < 0 || x + col >= c->width) continue;
            to[x + col] = gui_blend(to[x + col], dot & 0xFFFFFF, (int)(dot >> 24));
        }
    }
}

// Pick an icon for an app from its name.
enum icon_kind icon_for_app(const char *label) {
    if (text_equal(label, "Starfield")) return ICON_STARFIELD;
    if (text_equal(label, "Doom")) return ICON_DOOM;
    if (text_equal(label, "Browser")) return ICON_BROWSER;
    if (text_equal(label, "Files")) return ICON_FILES;
    if (text_equal(label, "Hello")) return ICON_HELLO;
    if (text_equal(label, "Countdown")) return ICON_COUNTDOWN;
    if (text_equal(label, "Oops")) return ICON_OOPS;
    return ICON_PROGRAM;
}
