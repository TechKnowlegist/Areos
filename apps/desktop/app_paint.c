// app_paint.c - the Paint window: draw pictures.
//
// The canvas starts black; the White canvas switch turns it white. Pick a tool,
// a size and a colour, then hold the left mouse button and draw. Pictures are
// saved as PNG files in the Pictures folder, and Files opens them here again.
//
// Keyboard: on the canvas, the arrow keys move a crosshair (with Ctrl, one dot
// at a time). Space puts the pen down and lifts it again. Ctrl+Z undoes,
// Ctrl+Y redoes, Ctrl+S saves. Tab moves to the buttons.
//
// A dot nobody has drawn on is EMPTY, which isn't a colour: it shows whatever
// the background is. That's why the background can change under a drawing.

#include "desktop.h"
#include "ramfs.h"
#include "web.h"

#define PIC_W 908
#define PIC_H 500
#define PIC_DOTS (PIC_W * PIC_H)
#define EMPTY 0x01000000u
#define UNDO_MAX 12

enum { TOOL_BRUSH, TOOL_ERASER, TOOL_LINE, TOOL_BOX, TOOL_OVAL, TOOL_FILL, TOOL_COUNT };
#define SIZE_COUNT 4
#define COLOR_COUNT 14

// What's in the window, in Tab order.
enum {
    CANVAS,
    TOOLS,
    SIZES = TOOLS + TOOL_COUNT,
    COLORS = SIZES + SIZE_COUNT,
    B_UNDO = COLORS + COLOR_COUNT, B_REDO, B_CLEAR, B_WHITE, B_SAVE, B_NEW,
    ITEM_COUNT,
};

static const char *const tool_names[TOOL_COUNT] = { "Brush", "Eraser", "Line", "Box", "Oval", "Fill" };
static const char *const size_names[SIZE_COUNT] = { "Thin", "Medium", "Thick", "Huge" };
static const int size_dots[SIZE_COUNT] = { 2, 7, 16, 34 };
static const struct { const char *name; uint32_t color; } colors[COLOR_COUNT] = {
    { "White", 0xFFFFFF }, { "Gray", 0x909090 }, { "Black", 0x000000 }, { "Red", 0xFF2020 },
    { "Orange", 0xFF8C00 }, { "Yellow", 0xFFE600 }, { "Green", 0x00FF00 }, { "Dark green", 0x0B7A2B },
    { "Light blue", 0x4FC3F7 }, { "Blue", 0x0000FF }, { "Purple", 0x9A3CFF }, { "Pink", 0xFF6EC7 },
    { "Brown", 0x8B5A2B }, { "Tan", 0xF1C27D },
};

static uint32_t *pic;                 // PIC_W x PIC_H
static bool white = false;            // the background: black, or white
static int tool = TOOL_BRUSH, size = 1, color = 6;

static uint32_t *undo_pic[UNDO_MAX], *redo_pic[UNDO_MAX];
static bool undo_white[UNDO_MAX], redo_white[UNDO_MAX];
static int undo_count = 0, redo_count = 0;

static bool pen_down = false;
static int start_x, start_y, last_x, last_y;
static int cross_x = PIC_W / 2, cross_y = PIC_H / 2;
static bool cross_shown = false;      // only when drawing from the keyboard

static int file_id = -1;
static uint32_t file_uid = 0;
static bool unsaved = false;
static bool new_armed = false;

static bool has_file(void) { return file_id >= 0 && ramfs_valid(file_id) && ramfs_uid(file_id) == file_uid; }
bool paint_unsaved(void) { return unsaved; }

// ---- Where everything goes ----

struct spot { int x, y, w; };
static struct spot spots[ITEM_COUNT];

#define SWATCH 34
#define TOOL_H 34
#define BUTTON_H 38

static int flow(int from, int to, int y, const int *widths, int fixed, int row_h) {
    int x = 16;
    for (int i = from; i < to; i++) {
        int w = widths != NULL ? widths[i - from] : fixed;
        if (i == SIZES) x += 16;      // a gap between the tools and the sizes
        if (x + w > content_w - 16 && x > 16) { x = 16; y += row_h; }
        spots[i] = (struct spot){ x, y, w };
        x += w + 6;
    }
    return y + row_h;
}

static int view_x, view_y, view_w, view_h;   // where the canvas is

static void lay_out(void) {
    static const int button_widths[6] = { 74, 74, 74, 206, 74, 150 };
    int y = flow(TOOLS, COLORS, 10, NULL, 78, TOOL_H + 6);
    y = flow(COLORS, B_UNDO, y + 2, NULL, SWATCH + 22, SWATCH + 6);
    int tall = flow(B_UNDO, ITEM_COUNT, 0, button_widths, 0, BUTTON_H + 6);
    int top = content_h - tall - 4;
    for (int i = B_UNDO; i < ITEM_COUNT; i++) spots[i].y += top;
    // As big as fits, keeping its shape.
    int room_w = content_w - 32, room_h = top - y - 12;
    if (room_h < 40) room_h = 40;
    view_w = room_w;
    view_h = room_w * PIC_H / PIC_W;
    if (view_h > room_h) { view_h = room_h; view_w = room_h * PIC_W / PIC_H; }
    view_x = (content_w - view_w) / 2;
    view_y = y + 4;
}

static char canvas_state[80];

static void describe_canvas(void) {
    text_copy(canvas_state, white ? "white, " : "black, ", sizeof(canvas_state));
    text_append(canvas_state, tool_names[tool], sizeof(canvas_state));
    if (tool != TOOL_ERASER) {
        text_append(canvas_state, ", ", sizeof(canvas_state));
        text_append(canvas_state, colors[color].name, sizeof(canvas_state));
    }
    if (pen_down) text_append(canvas_state, ", pen down", sizeof(canvas_state));
}

static int build(struct gui_item *items, int max) {
    (void)max;
    lay_out();
    describe_canvas();
    items[CANVAS] = (struct gui_item){ .name = "Canvas", .role = GUI_ROLE_CANVAS, .action = ACTION(A_CONTENT, CANVAS),
        .state = canvas_state, .x = view_x, .y = view_y, .w = view_w, .h = view_h };
    static const char *const buttons[6] = { "Undo", "Redo", "Clear", "White canvas", "Save", "New" };
    for (int i = TOOLS; i < ITEM_COUNT; i++) {
        struct gui_item it = { .role = GUI_ROLE_RADIO, .action = ACTION(A_CONTENT, i),
            .x = spots[i].x, .y = spots[i].y, .w = spots[i].w, .h = TOOL_H };
        if (i < SIZES) { it.name = tool_names[i - TOOLS]; it.checked = tool == i - TOOLS; }
        else if (i < COLORS) { it.name = size_names[i - SIZES]; it.checked = size == i - SIZES; }
        else if (i < B_UNDO) { it.name = colors[i - COLORS].name; it.checked = color == i - COLORS; it.h = SWATCH; }
        else {
            it.name = buttons[i - B_UNDO];
            it.role = GUI_ROLE_BUTTON;
            it.h = BUTTON_H;
            if (i == B_WHITE) { it.role = GUI_ROLE_SWITCH; it.checked = white; }
            if (i == B_NEW && new_armed) it.name = "New (press again)";
        }
        items[i] = it;
    }
    return ITEM_COUNT;
}

// ---- Undo ----

static void copy_dots(uint32_t *to, const uint32_t *from) { memcpy(to, from, PIC_DOTS * sizeof(uint32_t)); }

// Put the picture on top of a pile. When the pile is full, the oldest one goes.
static void pile_push(uint32_t **pile, bool *whites, int *count) {
    if (*count == UNDO_MAX) {
        uint32_t *oldest = pile[0];
        for (int i = 1; i < UNDO_MAX; i++) { pile[i - 1] = pile[i]; whites[i - 1] = whites[i]; }
        pile[UNDO_MAX - 1] = oldest;
        (*count)--;
    }
    if (pile[*count] == NULL) pile[*count] = malloc(PIC_DOTS * sizeof(uint32_t));
    if (pile[*count] == NULL) return;     // no memory: drawing still works, undo doesn't go as far
    copy_dots(pile[*count], pic);
    whites[*count] = white;
    (*count)++;
}

static void about_to_change(void) {
    pile_push(undo_pic, undo_white, &undo_count);
    redo_count = 0;
    unsaved = true;
    new_armed = false;
}

static void step_back(bool redo) {
    uint32_t **from = redo ? redo_pic : undo_pic;
    int *count = redo ? &redo_count : &undo_count;
    if (*count == 0) { gui_announce(redo ? "Nothing to redo." : "Nothing to undo."); return; }
    if (redo) pile_push(undo_pic, undo_white, &undo_count);
    else pile_push(redo_pic, redo_white, &redo_count);
    (*count)--;
    copy_dots(pic, from[*count]);
    white = redo ? redo_white[*count] : undo_white[*count];
    unsaved = true;
    gui_announce(redo ? "Redone." : "Undone.");
}

// ---- Drawing on the picture ----

static uint32_t ink(void) { return tool == TOOL_ERASER ? EMPTY : colors[color].color; }

static void dot(int cx, int cy) {
    int d = size_dots[size];
    int x0 = cx - d / 2, y0 = cy - d / 2;
    uint32_t paint = ink();
    for (int y = 0; y < d; y++) {
        if (y0 + y < 0 || y0 + y >= PIC_H) continue;
        for (int x = 0; x < d; x++) {
            if (x0 + x < 0 || x0 + x >= PIC_W) continue;
            int dx = 2 * x - d + 1, dy = 2 * y - d + 1;
            if (dx * dx + dy * dy <= d * d) pic[(y0 + y) * PIC_W + x0 + x] = paint;
        }
    }
}

static int distance(int a, int b) { return a > b ? a - b : b - a; }

static void line(int x0, int y0, int x1, int y1) {
    int steps = distance(x0, x1) > distance(y0, y1) ? distance(x0, x1) : distance(y0, y1);
    if (steps == 0) { dot(x0, y0); return; }
    for (int i = 0; i <= steps; i++) dot(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps);
}

static void box(int x0, int y0, int x1, int y1) {
    line(x0, y0, x1, y0); line(x1, y0, x1, y1); line(x1, y1, x0, y1); line(x0, y1, x0, y0);
}

static int square_root(int64_t n) {
    int64_t low = 0, high = 46340;
    while (low < high) {
        int64_t middle = (low + high + 1) / 2;
        if (middle * middle <= n) low = middle; else high = middle - 1;
    }
    return (int)low;
}

// An oval that just fits the box. Going along both directions leaves no gaps.
static void oval(int x0, int y0, int x1, int y1) {
    int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    int rx = distance(x0, x1) / 2, ry = distance(y0, y1) / 2;
    if (rx == 0 || ry == 0) { line(x0, y0, x1, y1); return; }
    for (int x = -rx; x <= rx; x++) {
        int y = square_root((int64_t)(rx * rx - x * x) * ry * ry / (rx * rx));
        dot(cx + x, cy - y); dot(cx + x, cy + y);
    }
    for (int y = -ry; y <= ry; y++) {
        int x = square_root((int64_t)(ry * ry - y * y) * rx * rx / (ry * ry));
        dot(cx - x, cy + y); dot(cx + x, cy + y);
    }
}

// Fill everything joined to (x, y) that has the same colour.
static void fill(int x, int y) {
    uint32_t from = pic[y * PIC_W + x], to = ink();
    if (from == to) return;
    int *waiting = malloc(PIC_DOTS * sizeof(int));
    if (waiting == NULL) { gui_announce("There isn't enough memory to fill."); return; }
    int count = 0;
    pic[y * PIC_W + x] = to;
    waiting[count++] = y * PIC_W + x;
    while (count > 0) {               // each dot waits at most once, so there's always room
        int at = waiting[--count], ax = at % PIC_W, ay = at / PIC_W;
        if (ax > 0 && pic[at - 1] == from)              { pic[at - 1] = to; waiting[count++] = at - 1; }
        if (ax < PIC_W - 1 && pic[at + 1] == from)      { pic[at + 1] = to; waiting[count++] = at + 1; }
        if (ay > 0 && pic[at - PIC_W] == from)          { pic[at - PIC_W] = to; waiting[count++] = at - PIC_W; }
        if (ay < PIC_H - 1 && pic[at + PIC_W] == from)  { pic[at + PIC_W] = to; waiting[count++] = at + PIC_W; }
    }
    free(waiting);
}

static void pen_start(int x, int y) {
    about_to_change();
    start_x = last_x = x;
    start_y = last_y = y;
    if (tool == TOOL_FILL) {
        fill(x, y);
        gui_line_start(); gui_line_add("Filled with "); gui_line_add(colors[color].name); gui_line_add("."); gui_line_say();
        return;
    }
    pen_down = true;
    dot(x, y);
}

static void pen_move(int x, int y) {
    if (!pen_down || (x == last_x && y == last_y)) return;
    if (tool == TOOL_BRUSH || tool == TOOL_ERASER) {
        line(last_x, last_y, x, y);
    } else if (undo_count > 0) {
        copy_dots(pic, undo_pic[undo_count - 1]);     // take back the last try at this shape
        if (tool == TOOL_LINE) line(start_x, start_y, x, y);
        else if (tool == TOOL_BOX) box(start_x, start_y, x, y);
        else oval(start_x, start_y, x, y);
    }
    last_x = x;
    last_y = y;
}

static void pen_lift(void) {
    if (!pen_down) return;
    pen_down = false;
    gui_line_start();
    if (tool == TOOL_ERASER) gui_line_add("Erased.");
    else {
        gui_line_add(colors[color].name);
        gui_line_add(" ");
        static const char *const made[TOOL_COUNT] = { "brush stroke.", "", "line.", "box.", "oval.", "" };
        gui_line_add(made[tool]);
    }
    gui_line_say();
}

// The other background. Black ink turns white and white turns black, so nothing disappears into it.
static void set_white(bool on) {
    about_to_change();
    white = on;
    for (int i = 0; i < PIC_DOTS; i++) {
        if (pic[i] == 0x000000) pic[i] = 0xFFFFFF;
        else if (pic[i] == 0xFFFFFF) pic[i] = 0x000000;
    }
    if (color == 0 && white) color = 2;
    else if (color == 2 && !white) color = 0;
}

// ---- Saving: writing a PNG ----
//
// A PNG is the picture's rows, squashed. Each row is stored as what changed from
// the row above, so plain areas become long runs of zeros, and a run is written
// as "the same again, this many times".

static uint8_t *out;
static int out_count, out_max;
static uint32_t bits;
static int bit_count;

static void put(uint8_t b) { if (out_count < out_max) out[out_count] = b; out_count++; }
static void put32(uint32_t v) { put((uint8_t)(v >> 24)); put((uint8_t)(v >> 16)); put((uint8_t)(v >> 8)); put((uint8_t)v); }

static void put_bits(uint32_t value, int count) {
    bits |= value << bit_count;
    bit_count += count;
    while (bit_count >= 8) { put((uint8_t)bits); bits >>= 8; bit_count -= 8; }
}

static void put_code(uint32_t code, int count) {      // these go in back to front
    uint32_t flipped = 0;
    for (int i = 0; i < count; i++) if (code & (1u << i)) flipped |= 1u << (count - 1 - i);
    put_bits(flipped, count);
}

static void put_symbol(int s) {                       // deflate's ready-made codes
    if (s < 144) put_code(0x30 + (uint32_t)s, 8);
    else if (s < 256) put_code(0x190 + (uint32_t)(s - 144), 9);
    else if (s < 280) put_code((uint32_t)(s - 256), 7);
    else put_code(0xC0 + (uint32_t)(s - 280), 8);
}

static void put_run(int length) {                     // "the last byte again, `length` times" (3 to 258)
    static const int base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const int extra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    int i = 28;
    while (base[i] > length) i--;
    put_symbol(257 + i);
    put_bits((uint32_t)(length - base[i]), extra[i]);
    put_code(0, 5);
}

static uint32_t checksum(const uint8_t *data, int count) {       // CRC-32
    uint32_t crc = 0xFFFFFFFFu;
    for (int i = 0; i < count; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

static int part_start;
static void part_begin(const char *name) {
    put32(0);
    part_start = out_count;
    for (int i = 0; i < 4; i++) put((uint8_t)name[i]);
}
static void part_end(void) {
    if (out_count > out_max) return;
    uint32_t n = (uint32_t)(out_count - part_start - 4);
    for (int i = 0; i < 4; i++) out[part_start - 4 + i] = (uint8_t)(n >> (24 - i * 8));
    put32(checksum(out + part_start, out_count - part_start));
}

static uint32_t shown_color(uint32_t p) { return p == EMPTY ? (white ? 0xFFFFFF : 0x000000) : p; }

static uint32_t sum_a, sum_b;
static int run_byte, run_length;
static void run_end(void) {
    while (run_length > 0) {
        if (run_length < 3) { put_symbol(run_byte); run_length--; continue; }
        int n = run_length > 258 ? 258 : run_length;
        put_run(n);
        run_length -= n;
    }
}
static void squash(uint8_t b) {
    sum_a = (sum_a + b) % 65521;
    sum_b = (sum_b + sum_a) % 65521;
    if (b == run_byte) { run_length++; return; }
    run_end();
    run_byte = b;
    put_symbol(b);
}

// Make a PNG in `out`. False if it didn't fit.
static bool make_png(void) {
    static const uint8_t signature[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    out_count = 0; bits = 0; bit_count = 0;
    sum_a = 1; sum_b = 0; run_byte = -1; run_length = 0;
    for (int i = 0; i < 8; i++) put(signature[i]);
    part_begin("IHDR");
    put32(PIC_W); put32(PIC_H);
    put(8); put(2); put(0); put(0); put(0);           // 8 bits each of red, green and blue
    part_end();
    part_begin("IDAT");
    put(0x78); put(0x01);
    put_bits(1, 1); put_bits(1, 2);                   // one block, with the ready-made codes
    for (int y = 0; y < PIC_H; y++) {
        squash(2);                                    // "what changed from the row above"
        for (int x = 0; x < PIC_W; x++) {
            uint32_t here = shown_color(pic[y * PIC_W + x]);
            uint32_t above = y > 0 ? shown_color(pic[(y - 1) * PIC_W + x]) : 0;
            for (int shift = 16; shift >= 0; shift -= 8) squash((uint8_t)((here >> shift) - (above >> shift)));
        }
    }
    run_end();
    put_symbol(256);
    if (bit_count > 0) put_bits(0, 8 - bit_count);
    put32((sum_b << 16) | sum_a);
    part_end();
    part_begin("IEND");
    part_end();
    return out_count <= out_max;
}

static int pictures_folder(void) {
    int dir = ramfs_find(ramfs_root(), "Pictures");
    if (dir >= 0 && ramfs_is_dir(dir)) return dir;
    dir = ramfs_create(ramfs_root(), "Pictures", true);
    return dir >= 0 ? dir : ramfs_root();
}

static void save(void) {
    pen_lift();
    out_max = RAMFS_MAX_FILE;
    out = malloc((size_t)out_max);
    if (out == NULL) { gui_announce("There isn't enough memory to save."); return; }
    int result = RAMFS_TOO_BIG;
    bool made = false;
    int id = has_file() ? file_id : -1;
    if (make_png()) {
        if (id < 0) {
            char name[RAMFS_NAME_MAX];
            int dir = pictures_folder();
            ramfs_unique_name(dir, "Drawing", ".png", name, sizeof(name));
            id = ramfs_create(dir, name, false);
            made = id >= 0;
        }
        result = id < 0 ? id : ramfs_write(id, (const char *)out, out_count);
    }
    free(out);
    out = NULL;
    if (result != RAMFS_OK) {
        if (made) ramfs_remove(id);
        gui_announce(ramfs_error_words(result));
        return;
    }
    file_id = id;
    file_uid = ramfs_uid(id);
    unsaved = false;
    char path[RAMFS_PATH_MAX];
    ramfs_path(id, path, sizeof(path));
    gui_line_start(); gui_line_add("Saved as "); gui_line_add(path); gui_line_add(". Rename it in Files."); gui_line_say();
    char toast[RAMFS_NAME_MAX + 20];
    text_copy(toast, "Saved ", sizeof(toast));
    text_append(toast, ramfs_name(id), sizeof(toast));
    toast_show(toast);
}

// ---- Starting and opening ----

static bool ready(void) {
    if (pic != NULL) return true;
    pic = malloc(PIC_DOTS * sizeof(uint32_t));
    if (pic == NULL) return false;
    for (int i = 0; i < PIC_DOTS; i++) pic[i] = EMPTY;
    return true;
}

static void start_over(void) {
    for (int i = 0; i < PIC_DOTS; i++) pic[i] = EMPTY;
    undo_count = redo_count = 0;
    pen_down = false;
    file_id = -1;
    unsaved = new_armed = false;
}

void paint_open_file(int id) {
    if (!ramfs_valid(id) || ramfs_is_dir(id)) return;
    if (has_file() && file_id == id) { open_window(WIN_PAINT); gui_announce("That picture is already open in Paint."); return; }
    if (unsaved) {
        open_window(WIN_PAINT);
        gui_announce("Paint has a drawing that isn't saved. Save it or press New first, then open the picture again.");
        return;
    }
    if (ramfs_size(id) > RAMFS_MAX_FILE) { gui_announce("That picture is too big for Paint."); return; }
    struct wimage *image = ready() ? img_decode(ramfs_data(id), (int)ramfs_size(id), 4000) : NULL;
    if (image == NULL || image->px == NULL || image->w <= 0 || image->h <= 0) {
        gui_announce("Paint couldn't open that picture.");
        return;
    }
    start_over();
    // Shrink big pictures to fit, and put small ones in the middle.
    int w = image->w, h = image->h;
    if (w > PIC_W) { h = h * PIC_W / w; w = PIC_W; }
    if (h > PIC_H) { w = w * PIC_H / h; h = PIC_H; }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    int left = (PIC_W - w) / 2, top = (PIC_H - h) / 2, blacks = 0, whites = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t p = image->px[(size_t)(y * image->h / h) * (size_t)image->w + (size_t)(x * image->w / w)];
            if ((p >> 24) < 128) continue;            // see-through
            p &= 0xFFFFFF;
            if (p == 0x000000) blacks++;
            if (p == 0xFFFFFF) whites++;
            pic[(top + y) * PIC_W + left + x] = p;
        }
    }
    // Only a picture this exact size, from a PNG, can be saved over without losing anything.
    int n = text_length(ramfs_name(id));
    const char *name = ramfs_name(id);
    bool same = image->w == PIC_W && image->h == PIC_H && !image->has_alpha && n > 4 && to_lower(name[n - 2]) == 'n';
    img_free_pixels(image);
    free(image);
    if (same) {
        // One of our own: the black or white behind it becomes the background again.
        white = whites > blacks;
        uint32_t back = white ? 0xFFFFFF : 0x000000;
        for (int i = 0; i < PIC_DOTS; i++) if (pic[i] == back) pic[i] = EMPTY;
        file_id = id;
        file_uid = ramfs_uid(id);
    }
    open_window(WIN_PAINT);
    gui_line_start(); gui_line_add("Opened "); gui_line_add(name); gui_line_add(".");
    if (!same) gui_line_add(" This is a copy: saving makes a new picture, and your original stays as it is.");
    gui_line_say();
}

// ---- Drawing the window ----

static void draw(struct gui_canvas *c, struct gui_item *items, int count, int focus) {
    (void)count;
    if (!ready()) { gui_text(c, 16, 60, "Not enough memory for Paint.", theme->text, 1); return; }
    for (int i = TOOLS; i < COLORS; i++) {
        struct gui_item it = items[i];
        it.role = GUI_ROLE_BUTTON;          // looks like a button, pressed in if it's the one you're using
        draw_window_item(c, &it, i == focus, i == hovered_window_item);
    }
    for (int i = COLORS; i < B_UNDO; i++) {
        struct gui_item *it = &items[i];
        gui_rounded(c, it->x, it->y, it->w, it->h, 8, it->checked ? theme->accent : (i == hovered_window_item ? theme->text_dim : theme->panel_border));
        gui_rounded(c, it->x + 3, it->y + 3, it->w - 6, it->h - 6, 6, colors[i - COLORS].color);
        if (it->checked) {            // a tick, so the choice doesn't depend on seeing the border
            uint32_t p = colors[i - COLORS].color;
            int bright = (int)(((p >> 16) & 255) * 3 + ((p >> 8) & 255) * 6 + (p & 255)) / 10;
            uint32_t mark = bright > 120 ? 0x000000 : 0xFFFFFF;
            int mx = it->x + it->w / 2, my = it->y + it->h / 2;
            gui_line(c, mx - 7, my, mx - 2, my + 5, 3, mark);
            gui_line(c, mx - 2, my + 5, mx + 7, my - 5, 3, mark);
        }
        if (i == focus) gui_outline(c, it->x - 3, it->y - 3, it->w + 6, it->h + 6, 11, 2, theme->text);
    }
    struct gui_item *v = &items[CANVAS];
    gui_frame(c, v->x - 2, v->y - 2, v->w + 4, v->h + 4, 2, focus == CANVAS ? theme->accent : theme->panel_border);
    for (int y = 0; y < v->h; y++) {
        int row = v->y + y;
        if (row < 0 || row >= c->height) continue;
        const uint32_t *from = pic + (size_t)(y * PIC_H / v->h) * PIC_W;
        uint32_t *to = c->pixels + (size_t)row * (size_t)c->width;
        for (int x = 0; x < v->w && v->x + x < c->width; x++) to[v->x + x] = shown_color(from[x * PIC_W / v->w]);
    }
    if (cross_shown && focus == CANVAS) {
        int x = v->x + cross_x * v->w / PIC_W, y = v->y + cross_y * v->h / PIC_H;
        uint32_t mark = pen_down ? theme->accent : 0x808080;
        gui_fill(c, x - 14, y, 10, 2, mark); gui_fill(c, x + 5, y, 10, 2, mark);
        gui_fill(c, x, y - 14, 2, 10, mark); gui_fill(c, x, y + 5, 2, 10, mark);
    }
    for (int i = B_UNDO; i < ITEM_COUNT; i++) draw_window_item(c, &items[i], i == focus, i == hovered_window_item);
    char status[RAMFS_NAME_MAX + 20];
    text_copy(status, has_file() ? ramfs_name(file_id) : "New drawing", sizeof(status));
    text_append(status, unsaved ? " (not saved)" : (has_file() ? " (saved)" : ""), sizeof(status));
    int left = items[B_NEW].x + items[B_NEW].w + 12;
    if (left + gui_text_width(status, 1) <= content_w - 16)
        gui_text(c, content_w - 16 - gui_text_width(status, 1), items[B_NEW].y + 12, status, theme->text_dim, 1);
}

// ---- Mouse and keyboard ----

static int between(int n, int low, int high) { return n < low ? low : (n > high ? high : n); }

static void to_picture(int x, int y, int *px, int *py) {
    *px = between((x - view_x) * PIC_W / (view_w > 0 ? view_w : 1), 0, PIC_W - 1);
    *py = between((y - view_y) * PIC_H / (view_h > 0 ? view_h : 1), 0, PIC_H - 1);
}

// The mouse moved with the button held, or let go.
static void drag(int x, int y, bool held) {
    int px, py;
    lay_out();
    to_picture(x, y, &px, &py);
    pen_move(px, py);
    if (!held) pen_lift();
}

static void say_place(void) {
    gui_line_start();
    gui_line_add_number(cross_x * 100 / (PIC_W - 1));
    gui_line_add(" percent across, ");
    gui_line_add_number(cross_y * 100 / (PIC_H - 1));
    gui_line_add(" percent down.");
    if (!pen_down) {
        uint32_t p = pic[cross_y * PIC_W + cross_x];
        for (int i = 0; i < COLOR_COUNT; i++) if (p == colors[i].color) { gui_line_add(" On "); gui_line_add(colors[i].name); gui_line_add("."); }
    }
    gui_line_say();
}

static void cross_press(void) {
    cross_shown = true;
    if (pen_down) { pen_lift(); return; }
    pen_start(cross_x, cross_y);
    if (pen_down) gui_announce("Pen down. Arrow keys draw, Space lifts it.");
}

static bool key(struct areos_key_event *e, struct gui_item *items, int count, int *focus) {
    (void)items; (void)count;
    if (!ready()) return false;
    if (ctrl_held) {
        switch (e->key) {
        case 'z': pen_lift(); step_back(false); return true;
        case 'y': pen_lift(); step_back(true); return true;
        case 's': save(); return true;
        }
    }
    if (*focus != CANVAS) return false;
    int step = ctrl_held ? 1 : 20, dx = 0, dy = 0;
    switch (e->key) {
    case AREOS_KEY_LEFT:  dx = -step; break;
    case AREOS_KEY_RIGHT: dx = step; break;
    case AREOS_KEY_UP:    dy = -step; break;
    case AREOS_KEY_DOWN:  dy = step; break;
    case AREOS_KEY_SPACE: case AREOS_KEY_ENTER: cross_press(); return true;
    case AREOS_KEY_TAB:   pen_lift(); return false;
    case AREOS_KEY_ESCAPE:
        if (pen_down) { pen_lift(); return true; }
        return false;
    default: return false;
    }
    cross_shown = true;
    cross_x = between(cross_x + dx, 0, PIC_W - 1);
    cross_y = between(cross_y + dy, 0, PIC_H - 1);
    pen_move(cross_x, cross_y);
    say_place();
    return true;
}

static void choose(int index) {
    if (!ready()) return;
    if (index == CANVAS) {
        if (click_x < 0) { cross_press(); return; }
        int x, y;
        pen_lift();
        lay_out();
        to_picture(click_x, click_y, &x, &y);
        cross_shown = false;
        cross_x = x;
        cross_y = y;
        pen_start(x, y);
        return;
    }
    pen_lift();
    if (index != B_NEW) new_armed = false;
    if (index < SIZES) tool = index - TOOLS;
    else if (index < COLORS) size = index - SIZES;
    else if (index < B_UNDO) {
        color = index - COLORS;
        if (tool == TOOL_ERASER) tool = TOOL_BRUSH;   // picking a colour means you want to draw
    }
    else if (index == B_UNDO) step_back(false);
    else if (index == B_REDO) step_back(true);
    else if (index == B_CLEAR) {
        about_to_change();
        for (int i = 0; i < PIC_DOTS; i++) pic[i] = EMPTY;
        gui_announce("Canvas cleared. Undo brings it back.");
    }
    else if (index == B_WHITE) set_white(!white);
    else if (index == B_SAVE) save();
    else if (index == B_NEW) {
        if (unsaved && !new_armed) {
            new_armed = true;
            gui_announce("This drawing isn't saved. Press New again to start over without saving.");
        } else {
            start_over();
            gui_announce("New drawing.");
        }
    }
    request_redraw();
}

static int menu(struct menu_entry *list, int x, int y) {
    (void)x; (void)y;
    list[0] = (struct menu_entry){ "Undo", ACTION(A_CONTENT, B_UNDO), undo_count == 0 };
    list[1] = (struct menu_entry){ "Redo", ACTION(A_CONTENT, B_REDO), redo_count == 0 };
    list[2] = (struct menu_entry){ white ? "Black canvas" : "White canvas", ACTION(A_CONTENT, B_WHITE), false };
    list[3] = (struct menu_entry){ "Save", ACTION(A_CONTENT, B_SAVE), false };
    list[4] = (struct menu_entry){ "Clear", ACTION(A_CONTENT, B_CLEAR), false };
    return 5;
}

static void opened(void) {
    ready();
    gui_announce("Hold the left mouse button and move to draw. With the keyboard, arrow keys move and Space puts the pen down. Tab moves to the tools.");
}

const struct window_app app_paint = {
    .title = "Paint", .icon = ICON_PAINT, .width = PIC_W + 32, .height = 650, .resizable = true,
    .build = build, .draw = draw, .key = key, .choose = choose, .opened = opened, .drag = drag, .menu = menu,
};
