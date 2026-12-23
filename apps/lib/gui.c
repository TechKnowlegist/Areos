// gui.c - the AREOS GUI toolkit for apps.

#include "gui.h"
#include "areos.h"
#include "font.h"

// ---- Drawing ----

void gui_fill(struct gui_canvas *c, int x, int y, int w, int h, uint32_t color) {
    // Clip to the canvas so callers can draw partly off-screen safely.
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->width ? c->width : x + w;
    int y1 = y + h > c->height ? c->height : y + h;
    for (int row = y0; row < y1; row++) {
        uint32_t *line = c->pixels + (size_t)row * (size_t)c->width;
        for (int col = x0; col < x1; col++) {
            line[col] = color;
        }
    }
}

void gui_frame(struct gui_canvas *c, int x, int y, int w, int h, int thickness, uint32_t color) {
    gui_fill(c, x, y, w, thickness, color);
    gui_fill(c, x, y + h - thickness, w, thickness, color);
    gui_fill(c, x, y, thickness, h, color);
    gui_fill(c, x + w - thickness, y, thickness, h, color);
}

static void draw_char(struct gui_canvas *c, int x, int y, char ch, uint32_t color, int scale) {
    if (ch < FONT_FIRST_CHAR || ch > FONT_LAST_CHAR) {
        ch = '?';
    }
    const uint8_t *glyph = font_glyphs[ch - FONT_FIRST_CHAR];
    for (int gy = 0; gy < FONT_HEIGHT; gy++) {
        for (int gx = 0; gx < FONT_WIDTH; gx++) {
            if (glyph[gy] & (0x80 >> gx)) {
                gui_fill(c, x + gx * scale, y + gy * scale, scale, scale, color);
            }
        }
    }
}

// An app with better letters than the built-in 8x16 ones can plug them in here
// (the desktop does: see desktop/ui_font.c).
const struct gui_letters *gui_letters = NULL;

void gui_text(struct gui_canvas *c, int x, int y, const char *text, uint32_t color, int scale) {
    if (gui_letters != NULL) { gui_letters->draw(c, x, y, text, color, scale, false); return; }
    for (int i = 0; text[i] != '\0'; i++) {
        draw_char(c, x + i * FONT_WIDTH * scale, y, text[i], color, scale);
    }
}

int gui_text_bold_width(const char *text, int scale) {
    return gui_letters != NULL ? gui_letters->width(text, scale, true) : gui_text_width(text, scale) + 1;
}

int gui_text_width(const char *text, int scale) {
    if (gui_letters != NULL) return gui_letters->width(text, scale, false);
    int length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length * FONT_WIDTH * scale;
}

int gui_text_height(int scale) {
    return FONT_HEIGHT * scale;
}

void gui_text_centered(struct gui_canvas *c, int center_x, int y, const char *text, uint32_t color, int scale) {
    gui_text(c, center_x - gui_text_width(text, scale) / 2, y, text, color, scale);
}

int gui_text_wrapped(struct gui_canvas *c, int x, int y, int max_width, const char *text,
                     uint32_t color, int scale) {
    int line_height = FONT_HEIGHT * scale + scale * (gui_letters != NULL ? 5 : 2);
    int line_y = y;
    char line[256];

    while (*text != '\0') {
        // Take as many whole words as fit on this line.
        int length = 0, fits = 0;
        while (text[length] != '\0' && text[length] != '\n' && length < 255) {
            line[length] = text[length];
            length++;
            line[length] = '\0';
            bool word_end = text[length] == '\0' || text[length] == '\n' || text[length] == ' ';
            if (!word_end) continue;
            if (gui_text_width(line, scale) > max_width && fits > 0) break;
            fits = length;
        }
        if (fits == 0) fits = length;   // one enormous word
        line[fits] = '\0';
        gui_text(c, x, line_y, line, color, scale);
        line_y += line_height;
        text += fits;
        while (*text == ' ') text++;
        if (*text == '\n') text++;
    }
    return line_y - y;
}

void gui_text_bold(struct gui_canvas *c, int x, int y, const char *text, uint32_t color, int scale) {
    if (gui_letters != NULL) { gui_letters->draw(c, x, y, text, color, scale, true); return; }
    gui_text(c, x, y, text, color, scale);
    gui_text(c, x + 1, y, text, color, scale);
}

// ---- Shapes and see-through drawing ----

void gui_fill_alpha(struct gui_canvas *c, int x, int y, int w, int h, uint32_t color, int alpha) {
    if (alpha >= 255) {
        gui_fill(c, x, y, w, h, color);
        return;
    }
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->width ? c->width : x + w;
    int y1 = y + h > c->height ? c->height : y + h;
    for (int row = y0; row < y1; row++) {
        uint32_t *line = c->pixels + (size_t)row * (size_t)c->width;
        for (int col = x0; col < x1; col++) {
            line[col] = gui_blend(line[col], color, alpha);
        }
    }
}

// Whole-number square root (for circles), without floating point.
static int isqrt(int n) {
    if (n <= 0) return 0;
    int x = n, y = (x + 1) / 2;
    while (y < x) {
        x = y;
        y = (x + n / x) / 2;
    }
    return x;
}

// ---- Smooth edges ----
//
// A curved edge cuts through pixels. Instead of colouring each one fully or not
// at all (which looks like a staircase), we work out how much of it is covered,
// 0 to 255, and mix in that much colour.
//
// Positions here are in half pixels, so the middle of a pixel is an odd number.

// How much of the pixel (dx2, dy2) half pixels from a circle's middle is inside it.
static int cover_circle(int dx2, int dy2, int radius2) {
    int distance = isqrt((dx2 * dx2 + dy2 * dy2) * 64);    // in 1/16 pixels
    int inside = radius2 * 8 - distance + 8;
    return inside <= 0 ? 0 : (inside >= 16 ? 255 : inside * 255 / 16);
}

// The same for a rounded box w x h, for the pixel (px, py) in it.
static int cover_box(int px, int py, int w, int h, int radius) {
    if (px < 0 || py < 0 || px >= w || py >= h) return 0;
    int dx = px < radius ? radius - px : (px >= w - radius ? px - (w - radius) + 1 : 0);
    int dy = py < radius ? radius - py : (py >= h - radius ? py - (h - radius) + 1 : 0);
    if (dx == 0 || dy == 0) return 255;
    return cover_circle(dx * 2 - 1, dy * 2 - 1, radius * 2);
}

static void blend_dot(struct gui_canvas *c, int x, int y, uint32_t color, int alpha) {
    if (alpha <= 0 || x < 0 || y < 0 || x >= c->width || y >= c->height) return;
    uint32_t *dot = &c->pixels[(size_t)y * (size_t)c->width + (size_t)x];
    *dot = gui_blend(*dot, color, alpha);
}

void gui_rounded_alpha(struct gui_canvas *c, int x, int y, int w, int h, int radius, uint32_t color, int alpha) {
    if (radius * 2 > h) radius = h / 2;
    if (radius * 2 > w) radius = w / 2;
    if (radius < 0) radius = 0;
    gui_fill_alpha(c, x, y + radius, w, h - radius * 2, color, alpha);
    for (int row = 0; row < radius; row++) {
        for (int col = 0; col < radius; col++) {
            int cover = cover_box(col, row, w, h, radius) * alpha / 255;
            blend_dot(c, x + col, y + row, color, cover);
            blend_dot(c, x + w - 1 - col, y + row, color, cover);
            blend_dot(c, x + col, y + h - 1 - row, color, cover);
            blend_dot(c, x + w - 1 - col, y + h - 1 - row, color, cover);
        }
        gui_fill_alpha(c, x + radius, y + row, w - radius * 2, 1, color, alpha);
        gui_fill_alpha(c, x + radius, y + h - 1 - row, w - radius * 2, 1, color, alpha);
    }
}

void gui_rounded(struct gui_canvas *c, int x, int y, int w, int h, int radius, uint32_t color) {
    gui_rounded_alpha(c, x, y, w, h, radius, color, 255);
}

void gui_outline(struct gui_canvas *c, int x, int y, int w, int h, int radius, int thickness, uint32_t color) {
    if (radius * 2 > h) radius = h / 2;
    if (radius * 2 > w) radius = w / 2;
    int band = radius > thickness ? radius : thickness;
    int inner = radius > thickness ? radius - thickness : 0;
    gui_fill(c, x + band, y, w - band * 2, thickness, color);
    gui_fill(c, x + band, y + h - thickness, w - band * 2, thickness, color);
    gui_fill(c, x, y + band, thickness, h - band * 2, color);
    gui_fill(c, x + w - thickness, y + band, thickness, h - band * 2, color);
    for (int row = 0; row < band; row++) {
        for (int col = 0; col < band; col++) {
            int cover = cover_box(col, row, w, h, radius)
                      - cover_box(col - thickness, row - thickness, w - thickness * 2, h - thickness * 2, inner);
            blend_dot(c, x + col, y + row, color, cover);
            blend_dot(c, x + w - 1 - col, y + row, color, cover);
            blend_dot(c, x + col, y + h - 1 - row, color, cover);
            blend_dot(c, x + w - 1 - col, y + h - 1 - row, color, cover);
        }
    }
}

void gui_circle(struct gui_canvas *c, int center_x, int center_y, int radius, uint32_t color) {
    for (int dy = -radius; dy <= radius; dy++) {
        // The solid part of the row in one go, then its two edges.
        int solid = radius > 2 && dy * dy < (radius - 1) * (radius - 1) ? isqrt((radius - 1) * (radius - 1) - dy * dy) : -1;
        if (solid >= 0) gui_fill(c, center_x - solid, center_y + dy, solid * 2 + 1, 1, color);
        for (int dx = solid + 1; dx <= radius; dx++) {
            int cover = cover_circle(dx * 2, dy * 2, radius * 2 + 1);
            blend_dot(c, center_x + dx, center_y + dy, color, cover);
            if (dx != 0) blend_dot(c, center_x - dx, center_y + dy, color, cover);
        }
    }
}

void gui_ring(struct gui_canvas *c, int center_x, int center_y, int radius, int thickness, uint32_t color) {
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = 0; dx <= radius; dx++) {
            int cover = cover_circle(dx * 2, dy * 2, radius * 2 + 1) - cover_circle(dx * 2, dy * 2, (radius - thickness) * 2 + 1);
            blend_dot(c, center_x + dx, center_y + dy, color, cover);
            if (dx != 0) blend_dot(c, center_x - dx, center_y + dy, color, cover);
        }
    }
}

void gui_line(struct gui_canvas *c, int x0, int y0, int x1, int y1, int thickness, uint32_t color) {
    int half = thickness / 2;
    if (x0 == x1 || y0 == y1) {      // straight: already sharp
        int left = x0 < x1 ? x0 : x1, top = y0 < y1 ? y0 : y1;
        gui_fill(c, left - half, top - half, (x0 < x1 ? x1 - x0 : x0 - x1) + thickness,
                 (y0 < y1 ? y1 - y0 : y0 - y1) + thickness, color);
        return;
    }
    // How far is each nearby pixel from the line? (Half pixels again.)
    int middle = thickness & 1;
    int ax = x0 * 2 + middle, ay = y0 * 2 + middle, vx = (x1 - x0) * 2, vy = (y1 - y0) * 2;
    int64_t length2 = (int64_t)vx * vx + (int64_t)vy * vy;
    int left = (x0 < x1 ? x0 : x1) - half - 1, right = (x0 > x1 ? x0 : x1) + half + 1;
    int top = (y0 < y1 ? y0 : y1) - half - 1, bottom = (y0 > y1 ? y0 : y1) + half + 1;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right >= c->width) right = c->width - 1;
    if (bottom >= c->height) bottom = c->height - 1;
    for (int y = top; y <= bottom; y++) {
        for (int x = left; x <= right; x++) {
            int px = x * 2 + 1 - ax, py = y * 2 + 1 - ay;
            int64_t along = (int64_t)px * vx + (int64_t)py * vy;
            if (along < 0) along = 0;
            if (along > length2) along = length2;
            // Nearest point on the line, in 1/8 of a half pixel.
            int dx = px * 8 - (int)(along * vx * 8 / length2), dy = py * 8 - (int)(along * vy * 8 / length2);
            if (dx > 2000 || dx < -2000 || dy > 2000 || dy < -2000) continue;
            int inside = thickness * 8 - isqrt(dx * dx + dy * dy) + 8;     // in 1/16 pixels
            blend_dot(c, x, y, color, inside <= 0 ? 0 : (inside >= 16 ? 255 : inside * 255 / 16));
        }
    }
}

void gui_shadow(struct gui_canvas *c, int x, int y, int w, int h, int size) {
    // Darkest beside the box and fading smoothly outwards, and a little lower
    // than the box, as if the light came from above.
    int drop = size / 4, corner = 10;
    for (int row = y - size + drop; row < y + h + size + drop; row++) {
        if (row < 0 || row >= c->height) continue;
        int dy = row < y + drop + corner ? y + drop + corner - row
               : (row >= y + h + drop - corner ? row - (y + h + drop - corner) + 1 : 0);
        bool beside = row >= y + corner && row < y + h - corner;
        bool within = row >= y && row < y + h;
        for (int col = x - size; col < x + w + size; col++) {
            // The box itself will be drawn over the middle, so skip that.
            if (within && col == x + (beside ? 0 : corner)) col = x + w - (beside ? 0 : corner);
            if (col < 0 || col >= c->width) continue;
            int dx = col < x + corner ? x + corner - col : (col >= x + w - corner ? col - (x + w - corner) + 1 : 0);
            int distance = (dx == 0 ? dy : (dy == 0 ? dx : isqrt(dx * dx + dy * dy))) - corner;
            if (distance >= size) continue;
            int left = distance <= 0 ? size : size - distance;
            blend_dot(c, col, row, 0x000000, 105 * left / size * left / size);
        }
    }
}

void gui_blit_rounded(struct gui_canvas *to, int x, int y, int w, int h, const struct gui_canvas *from,
                      int radius, int alpha) {
    if (w <= 0 || h <= 0 || alpha <= 0) return;
    bool same = w == from->width && h == from->height;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > to->width ? to->width : x + w;
    int y1 = y + h > to->height ? to->height : y + h;
    for (int row = y0; row < y1; row++) {
        const uint32_t *source = from->pixels + (size_t)((row - y) * from->height / h) * (size_t)from->width;
        uint32_t *dest = to->pixels + (size_t)row * (size_t)to->width;
        bool corners = row - y < radius || row - y >= h - radius;
        if (same && alpha >= 255 && !corners) {
            for (int col = x0; col < x1; col++) dest[col] = source[col - x];
            continue;
        }
        for (int col = x0; col < x1; col++) {
            uint32_t pixel = same ? source[col - x] : source[(col - x) * from->width / w];
            int a = alpha;
            if (corners && (col - x < radius || col - x >= w - radius)) a = cover_box(col - x, row - y, w, h, radius) * alpha / 255;
            dest[col] = a >= 255 ? pixel : gui_blend(dest[col], pixel, a);
        }
    }
}

void gui_blit_part(struct gui_canvas *to, int x, int y, int w, int h, const struct gui_canvas *from,
                   int from_x, int from_y, int radius, int alpha) {
    for (int row = 0; row < h; row++) {
        int ty = y + row, fy = from_y + row;
        if (ty < 0 || ty >= to->height) continue;
        if (fy < 0) fy = 0;
        if (fy >= from->height) fy = from->height - 1;
        const uint32_t *source = from->pixels + (size_t)fy * (size_t)from->width;
        uint32_t *dest = to->pixels + (size_t)ty * (size_t)to->width;
        bool corners = row < radius || row >= h - radius;
        for (int col = 0; col < w; col++) {
            int tx = x + col, fx = from_x + col;
            if (tx < 0 || tx >= to->width) continue;
            if (fx < 0) fx = 0;
            if (fx >= from->width) fx = from->width - 1;
            int a = corners ? cover_box(col, row, w, h, radius) * alpha / 255 : alpha;
            dest[tx] = a >= 255 ? source[fx] : gui_blend(dest[tx], source[fx], a);
        }
    }
}

void gui_blit(struct gui_canvas *to, int x, int y, const struct gui_canvas *from) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + from->width > to->width ? to->width : x + from->width;
    int y1 = y + from->height > to->height ? to->height : y + from->height;
    if (x1 <= x0) return;
    for (int row = y0; row < y1; row++) {
        const uint32_t *source = from->pixels + (size_t)(row - y) * (size_t)from->width + (x0 - x);
        uint32_t *dest = to->pixels + (size_t)row * (size_t)to->width + x0;
        for (int col = 0; col < x1 - x0; col++) {
            dest[col] = source[col];
        }
    }
}

void gui_blit_scaled(struct gui_canvas *to, int x, int y, int w, int h,
                     const struct gui_canvas *from, int alpha) {
    if (w <= 0 || h <= 0 || alpha <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > to->width ? to->width : x + w;
    int y1 = y + h > to->height ? to->height : y + h;
    for (int row = y0; row < y1; row++) {
        int source_y = (row - y) * from->height / h;
        const uint32_t *source = from->pixels + (size_t)source_y * (size_t)from->width;
        uint32_t *dest = to->pixels + (size_t)row * (size_t)to->width;
        for (int col = x0; col < x1; col++) {
            uint32_t pixel = source[(col - x) * from->width / w];
            dest[col] = alpha >= 255 ? pixel : gui_blend(dest[col], pixel, alpha);
        }
    }
}

int gui_ease_out(int progress) {
    if (progress <= 0) return 0;
    if (progress >= 1000) return 1000;
    int left = 1000 - progress;              // 1 - t
    return 1000 - left * left / 1000 * left / 1000;  // 1 - (1 - t)^3
}

// ---- Themes ----
// Dark: the AREOS look. Light: dark text on a soft background, with
// deeper green and blue so they stay readable on white.

const struct gui_theme gui_theme_dark = {
    .name = "dark",
    .background   = 0x0C1218,
    .stars        = 0x1E3A40,
    .panel        = 0x161F28,
    .panel_border = 0x2C3B47,
    .text         = 0xF0F6F4,
    .text_dim     = 0x9AAAB8,
    .accent       = 0x3DFF9A,
    .accent2      = 0x4FC3F7,
    .hover        = 0x222E39,
    .selected     = 0x173A30,
};

const struct gui_theme gui_theme_light = {
    .name = "light",
    .background   = 0xF1F5F8,
    .stars        = 0xC9DCE6,
    .panel        = 0xFFFFFF,
    .panel_border = 0xCBD8DF,
    .text         = 0x0A0F14,
    .text_dim     = 0x4A5C6A,
    .accent       = 0x0B7A4B,
    .accent2      = 0x0B6FA4,
    .hover        = 0xE1EEF4,
    .selected     = 0xD3F0E2,
};

// ---- Accessibility ----

static bool partial_line = false;  // typed characters are waiting on the current line
static char line[512];
static size_t line_length = 0;

static void finish_partial_line(void) {
    if (partial_line) {
        areos_print("\n");
        partial_line = false;
    }
}

void gui_announce(const char *text) {
    finish_partial_line();
    areos_print(text);
    areos_print("\n");
}

void gui_line_start(void) {
    line_length = 0;
    line[0] = '\0';
}

void gui_line_add(const char *text) {
    for (size_t i = 0; text[i] != '\0' && line_length < sizeof(line) - 1; i++) {
        line[line_length++] = text[i];
    }
    line[line_length] = '\0';
}

void gui_line_add_number(int number) {
    char digits[12];
    int count = 0;
    if (number < 0) {
        gui_line_add("-");
        number = -number;
    }
    do {
        digits[count++] = (char)('0' + number % 10);
        number /= 10;
    } while (number > 0);
    char text[12];
    for (int i = 0; i < count; i++) {
        text[i] = digits[count - 1 - i];
    }
    text[count] = '\0';
    gui_line_add(text);
}

void gui_line_say(void) {
    gui_announce(line);
}

static const char *role_name(enum gui_role role) {
    switch (role) {
    case GUI_ROLE_BUTTON:     return "button";
    case GUI_ROLE_RADIO:      return "radio button";
    case GUI_ROLE_TEXT_FIELD: return "edit text";
    case GUI_ROLE_APP:        return "app";
    case GUI_ROLE_ICON:       return "icon";
    case GUI_ROLE_MENU_ITEM:  return "menu item";
    case GUI_ROLE_TASKBAR:    return "taskbar button";
    case GUI_ROLE_SLIDER:     return "slider";
    case GUI_ROLE_SWITCH:     return "toggle";
    case GUI_ROLE_TAB:        return "tab";
    case GUI_ROLE_LINK:       return "link";
    case GUI_ROLE_HEADING:    return "heading";
    case GUI_ROLE_DOCUMENT:   return "web page";
    case GUI_ROLE_LIST:       return "list";
    case GUI_ROLE_CANVAS:     return "drawing area";
    }
    return "item";
}

void gui_announce_item(const struct gui_item *item, int position, int count, bool detailed) {
    gui_line_start();
    gui_line_add(item->name);
    gui_line_add(", ");
    gui_line_add(role_name(item->role));
    if (item->role == GUI_ROLE_RADIO) {
        gui_line_add(item->checked ? ", selected" : ", not selected");
    }
    if (item->role == GUI_ROLE_TAB && item->checked) {
        gui_line_add(", selected");
    }
    if (item->role == GUI_ROLE_SWITCH) {
        gui_line_add(item->checked ? ", on" : ", off");
    }
    if (item->role == GUI_ROLE_SLIDER && item->value != NULL) {
        gui_line_add(", ");
        gui_line_add(item->value);
    }
    if (item->role == GUI_ROLE_TEXT_FIELD && item->value != NULL) {
        if (item->value[0] != '\0') {
            gui_line_add(", ");
            gui_line_add(item->value);
        } else {
            gui_line_add(", blank");
        }
    }
    if (item->state != NULL && item->state[0] != '\0') {
        gui_line_add(", ");
        gui_line_add(item->state);
    }
    if (item->disabled) {
        gui_line_add(", unavailable");
    }
    gui_line_add(".");
    if (detailed) {
        gui_line_add(" ");
        gui_line_add_number(position);
        gui_line_add(" of ");
        gui_line_add_number(count);
        gui_line_add(".");
    }
    gui_line_say();
}

void gui_echo_char(char c) {
    areos_write(&c, 1);
    partial_line = true;
}

void gui_echo_backspace(void) {
    areos_write("\b", 1);
}
