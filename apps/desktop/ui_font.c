// ui_font.c - the desktop's own letters: Inter, drawn smoothly.
//
// gui.c asks for text by "scale": 1 is normal text in a line 16 pixels tall, 2 is
// a heading in a line 32 tall, and so on. This turns that into real font sizes and
// centres the letters in the line. Typing areas use Liberation Mono instead, where
// every letter is exactly 8 pixels wide.

#include "desktop.h"
#include "web_font.h"

static int size_for(int scale) {
    return scale <= 1 ? 14 : 12 * scale;
}

static void blend_letter(struct gui_canvas *c, int x, int y, const struct wglyph *g, uint32_t color) {
    if (g == NULL || g->alpha == NULL) return;
    x += g->x;
    y += g->y;
    for (int row = 0; row < g->h; row++) {
        if (y + row < 0 || y + row >= c->height) continue;
        uint32_t *line = c->pixels + (size_t)(y + row) * (size_t)c->width;
        const uint8_t *alpha = g->alpha + (size_t)row * (size_t)g->w;
        for (int col = 0; col < g->w; col++) {
            if (alpha[col] == 0 || x + col < 0 || x + col >= c->width) continue;
            line[x + col] = gui_blend(line[x + col], color, alpha[col]);
        }
    }
}

static int baseline(int y, int scale) {
    int capital = size_for(scale) * 727 / 1000;      // how tall Inter's capital letters are
    return y + (16 * scale + capital + 1) / 2;
}

static void draw_text(struct gui_canvas *c, int x, int y, const char *text, uint32_t color, int scale, bool bold) {
    int font = wfont_pick(WF_DESKTOP, bold, false), size = size_for(scale);
    int pen = x * 64;                                 // in 1/64 pixels
    const char *end = text + text_length(text);
    y = baseline(y, scale);
    while (text < end) {
        uint32_t letter = w_utf8_next(&text, end);
        int at = pen + 8;                             // the nearest quarter of a pixel
        blend_letter(c, at >> 6, y, wfont_glyph_shifted(font, size, letter, (at >> 4) & 3), color);
        pen += wfont_advance(font, size, letter);
    }
}

static int text_width(const char *text, int scale, bool bold) {
    return (wfont_text_width(wfont_pick(WF_DESKTOP, bold, false), size_for(scale), text, text_length(text)) + 32) / 64;
}

static const struct gui_letters letters = { draw_text, text_width };

void ui_font_start(void) {
    gui_letters = &letters;
}

void text_mono(struct gui_canvas *c, int x, int y, const char *text, uint32_t color, int scale, bool bold) {
    int font = wfont_pick(WF_MONO, bold, false);
    for (int i = 0; text[i] != '\0'; i++) {
        blend_letter(c, x + i * 8 * scale, y + 12 * scale, wfont_glyph(font, 13 * scale, (uint8_t)text[i]), color);
    }
}

void text_fitted(struct gui_canvas *c, int x, int y, int max_width, const char *text, uint32_t color, int scale) {
    if (gui_text_width(text, scale) <= max_width) { gui_text(c, x, y, text, color, scale); return; }
    char shown[256];
    text_copy(shown, text, sizeof(shown) - 4);
    int n = text_length(shown);
    do {
        shown[n > 0 ? --n : 0] = '\0';
        while (n > 0 && shown[n - 1] == ' ') shown[--n] = '\0';
        text_append(shown, "\u2026", sizeof(shown));      // "..."
        if (gui_text_width(shown, scale) <= max_width) break;
        shown[n] = '\0';
    } while (n > 0);
    gui_text(c, x, y, shown, color, scale);
}
