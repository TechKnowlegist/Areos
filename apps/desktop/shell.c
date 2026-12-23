// shell.c - the desktop's furniture: icons, taskbar, the AREOS launcher
// (the start menu), quick settings, notifications.

#include "desktop.h"

// ---- Desktop icons ----

#define ICON_CELL_W 104
#define ICON_CELL_H 108
#define ICON_SIZE   56

int desktop_items(struct gui_item *items, int max) {
    int rows = (screen.height - TASKBAR_H - 24) / ICON_CELL_H;
    if (rows < 1) rows = 1;
    int count = 0;
    for (int i = 0; i < launchable_count && count < max; i++) {
        if (!launchables[i].on_desktop) continue;
        int column = count / rows, row = count % rows;
        items[count] = (struct gui_item){
            .name = launchables[i].label, .role = GUI_ROLE_ICON, .action = ACTION(A_LAUNCH, i),
            .x = 16 + column * ICON_CELL_W, .y = 16 + row * ICON_CELL_H,
            .w = ICON_CELL_W - 8, .h = ICON_CELL_H - 8,
        };
        count++;
    }
    return count;
}

// Text with a soft shadow, so it's readable on any wallpaper.
static void shadowed_text(int center_x, int y, const char *text, uint32_t color, uint32_t shadow) {
    int x = center_x - gui_text_width(text, 1) / 2;
    gui_text(&screen, x + 1, y + 1, text, shadow, 1);
    gui_text(&screen, x, y + 1, text, shadow, 1);
    gui_text(&screen, x - 1, y, text, shadow, 1);
    gui_text(&screen, x, y, text, color, 1);
}

void shell_draw_desktop_icons(int focus, int hovered) {
    struct gui_item items[MAX_LAUNCHABLES];
    int count = desktop_items(items, MAX_LAUNCHABLES);
    bool light = light_mode;
    uint32_t label_color = light ? 0x0A0F14 : 0xFFFFFF;
    uint32_t outline = light ? 0xFFFFFF : 0x000000;
    for (int i = 0; i < count; i++) {
        struct gui_item *it = &items[i];
        int lit = glide(0x1C000u + (uint32_t)i, i == focus ? 255 : (i == hovered ? 150 : 0));
        if (lit > 0) gui_rounded_alpha(&screen, it->x, it->y, it->w, it->h, 10, light ? 0x0B3A4A : 0xFFFFFF, lit * 44 / 255);
        if (i == focus) draw_focus_ring(&screen, it->x, it->y, it->w, it->h, 10);
        int index = ACTION_INDEX(it->action);
        icon_draw(&screen, launchables[index].icon, it->x + (it->w - ICON_SIZE) / 2, it->y + 8, ICON_SIZE);
        // The label, split onto two lines if it's long.
        const char *label = it->name;
        int split = -1, middle = it->x + it->w / 2, label_y = it->y + ICON_SIZE + 16;
        if (gui_text_width(label, 1) > it->w) {
            for (int c = 0; label[c] != '\0'; c++) if (label[c] == ' ') split = c;
        }
        if (split < 0) {
            shadowed_text(middle, label_y, label, label_color, outline);
        } else {
            char first[40];
            text_copy(first, label, split + 1);
            shadowed_text(middle, label_y, first, label_color, outline);
            shadowed_text(middle, label_y + 17, label + split + 1, label_color, outline);
        }
    }
}

// ---- Taskbar ----

#define START_BUTTON_SIZE 44
#define TASK_BUTTON_W 184

static char clock_text[24];
static char date_text[32];
static char clock_spoken[64];

static const char *month_short[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
static const char *month_long[] = { "January", "February", "March", "April", "May", "June", "July",
                                    "August", "September", "October", "November", "December" };

static void update_clock(void) {
    struct areos_date_time t = areos_date_time();
    int month = (t.month >= 1 && t.month <= 12) ? t.month - 1 : 0;
    int hour12 = t.hour % 12 == 0 ? 12 : t.hour % 12;
    clock_text[0] = '\0';
    if (clock_24h) {
        if (t.hour < 10) text_append(clock_text, "0", 24);
        text_append_number(clock_text, t.hour, 24);
    } else {
        text_append_number(clock_text, hour12, 24);
    }
    text_append(clock_text, t.minute < 10 ? ":0" : ":", 24);
    text_append_number(clock_text, t.minute, 24);
    if (!clock_24h) text_append(clock_text, t.hour < 12 ? " AM" : " PM", 24);
    date_text[0] = '\0';
    text_append(date_text, month_short[month], 32);
    text_append(date_text, " ", 32);
    text_append_number(date_text, t.day, 32);
    text_append(date_text, ", ", 32);
    text_append_number(date_text, t.year, 32);
    text_copy(clock_spoken, "Clock: ", 64);
    text_append(clock_spoken, clock_text, 64);
    text_append(clock_spoken, ", ", 64);
    text_append(clock_spoken, month_long[month], 64);
    text_append(clock_spoken, " ", 64);
    text_append_number(clock_spoken, t.day, 64);
}

int taskbar_items(struct gui_item *items, int max) {
    int top = screen.height - TASKBAR_H;
    int count = 0;
    update_clock();
    items[count++] = (struct gui_item){ .name = "AREOS launcher", .role = GUI_ROLE_BUTTON,
        .action = ACTION(A_START_BUTTON, 0), .x = 8, .y = top + 4,
        .w = START_BUTTON_SIZE, .h = START_BUTTON_SIZE };
    // One button per open window, in a steady order so they don't jump about.
    struct window *front = window_top();
    int x = 8 + START_BUTTON_SIZE + 12;
    for (int k = 0; k < WIN_COUNT && count < max - 1; k++) {
        struct window *w = &windows[k];
        if (!w->open) continue;
        items[count++] = (struct gui_item){ .name = w->title, .role = GUI_ROLE_TASKBAR,
            .action = ACTION(A_TASKBAR_WINDOW, k), .x = x, .y = top + 4, .w = TASK_BUTTON_W,
            .h = START_BUTTON_SIZE, .state = w->minimized ? "minimized" : (w == front ? "active" : "") };
        x += TASK_BUTTON_W + 6;
    }
    items[count++] = (struct gui_item){ .name = "Quick settings", .role = GUI_ROLE_BUTTON,
        .action = ACTION(A_QUICK_BUTTON, 0), .x = screen.width - 132 - START_BUTTON_SIZE - 8, .y = top + 4,
        .w = START_BUTTON_SIZE, .h = START_BUTTON_SIZE };
    items[count++] = (struct gui_item){ .name = clock_spoken, .role = GUI_ROLE_BUTTON,
        .action = ACTION(A_NONE, 0), .x = screen.width - 132, .y = top + 4, .w = 124,
        .h = START_BUTTON_SIZE };
    return count;
}

void shell_draw_taskbar(int focus, int hovered) {
    int top = screen.height - TASKBAR_H;
    glass_draw(&screen, 0, top, screen.width, TASKBAR_H, 0, 255);
    gui_fill_alpha(&screen, 0, top, screen.width, 1, theme->text, 26);

    struct gui_item items[16];
    int count = taskbar_items(items, 16);
    for (int i = 0; i < count; i++) {
        struct gui_item *it = &items[i];
        bool is_focus = i == focus, is_hover = i == hovered;
        bool pressed = (ACTION_KIND(it->action) == A_START_BUTTON && start_is_open()) || (ACTION_KIND(it->action) == A_QUICK_BUTTON && quick_is_open());
        int lit = glide(0x7A500u + (uint32_t)it->action, is_hover || is_focus || pressed ? 255 : 0);
        if (lit > 0) gui_rounded_alpha(&screen, it->x, it->y, it->w, it->h, 8, theme->text, lit * 28 / 255);
        if (ACTION_KIND(it->action) == A_START_BUTTON) {
            icon_draw(&screen, ICON_LOGO, it->x + 2, it->y + 2, START_BUTTON_SIZE - 4);
        } else if (ACTION_KIND(it->action) == A_QUICK_BUTTON) {
            icon_draw(&screen, ICON_QUICK, it->x + 6, it->y + 6, START_BUTTON_SIZE - 12);
        } else if (ACTION_KIND(it->action) == A_TASKBAR_WINDOW) {
            struct window *w = &windows[ACTION_INDEX(it->action)];
            bool active = it->state != NULL && text_equal(it->state, "active");
            // A line under the button: long for the window in front, short for the others.
            int front = glide(0x7A900u + (uint32_t)it->action, active ? 255 : 0);
            if (front > 0) gui_rounded_alpha(&screen, it->x, it->y, it->w, it->h, 8, theme->text, front * 22 / 255);
            int line = 10 + 22 * front / 255;
            gui_rounded(&screen, it->x + (it->w - line) / 2, it->y + it->h - 4, line, 3, 1, gui_blend(theme->text_dim, theme->accent, front));
            icon_draw(&screen, w->icon, it->x + 8, it->y + 10, 24);
            text_fitted(&screen, it->x + 42, it->y + 14, it->w - 52, w->title, w->minimized ? theme->text_dim : theme->text, 1);
        } else {
            // The clock.
            gui_text_bold(&screen, it->x + it->w - 10 - gui_text_bold_width(clock_text, 1), it->y + 4,
                          clock_text, theme->text, 1);
            gui_text(&screen, it->x + it->w - 10 - gui_text_width(date_text, 1), it->y + 23,
                     date_text, theme->text_dim, 1);
        }
        if (is_focus) {
            draw_focus_ring(&screen, it->x, it->y, it->w, it->h, 8);
        }
    }
}

// ---- The AREOS launcher (the start menu) ----

//
// A search box at the top, a grid of apps, and Lock, Restart and Turn off along the
// bottom. Typing anything searches, wherever you are in it.

#define START_W 600
#define START_CELL_W 110
#define START_CELL_H 104
#define START_TOP 88                 // where the apps start
#define START_BOTTOM 72              // the strip along the bottom
#define START_ANIM_MS 190

static char query[32];
static int found[MAX_LAUNCHABLES];   // the apps that match it
static int found_count = 0;

static bool contains(const char *text, const char *part) {
    for (int i = 0; text[i] != '\0'; i++) {
        int k = 0;
        while (part[k] != '\0' && to_lower(text[i + k]) == to_lower(part[k])) k++;
        if (part[k] == '\0') return true;
    }
    return part[0] == '\0';
}

static void search(void) {
    found_count = 0;
    // Names that start with it first, then names with it somewhere inside.
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < launchable_count; i++) {
            int k = 0;
            while (query[k] != '\0' && to_lower(launchables[i].label[k]) == to_lower(query[k])) k++;
            bool starts = query[k] == '\0';
            if (pass == 0 ? starts : (!starts && contains(launchables[i].label, query))) found[found_count++] = i;
        }
    }
}

int start_best(void) { return query[0] != '\0' && found_count > 0 ? found[0] : -1; }

void start_type(struct areos_key_event *e) {
    int length = text_length(query);
    if (e->key == AREOS_KEY_BACKSPACE) {
        if (length == 0) return;
        query[length - 1] = '\0';
        gui_echo_backspace();
    } else if (length < (int)sizeof(query) - 1 && !(e->character == ' ' && length == 0)) {
        query[length] = e->character;
        query[length + 1] = '\0';
        gui_echo_char(e->character);
    }
    search();
    gui_line_start();
    if (query[0] == '\0') gui_line_add("All apps.");
    else if (found_count == 0) gui_line_add("No apps match.");
    else {
        gui_line_add(launchables[found[0]].label);
        gui_line_add(found_count == 1 ? ". Enter opens it." : ", and ");
        if (found_count > 1) { gui_line_add_number(found_count - 1); gui_line_add(" more. Enter opens the first."); }
    }
    gui_line_say();
    request_redraw();
}

static bool start_open_now = false;
static bool start_closing = false;
static uint64_t start_anim_start = 0;

static int start_h(void) {
    int rows = (launchable_count + START_COLUMNS - 1) / START_COLUMNS;
    return START_TOP + rows * START_CELL_H + 8 + START_BOTTOM;       // the same height while searching
}
static int start_x(void) { return 10; }
static int start_y(void) { return screen.height - TASKBAR_H - 10 - start_h(); }

int start_items(struct gui_item *items, int max) {
    int count = 0;
    int x = start_x(), y = start_y();
    items[count++] = (struct gui_item){ .name = "Search apps", .role = GUI_ROLE_TEXT_FIELD, .action = ACTION(A_SEARCH, 0),
        .value = query, .x = x + 24, .y = y + 22, .w = START_W - 48, .h = 42 };
    int left = x + (START_W - START_COLUMNS * START_CELL_W) / 2;
    for (int i = 0; i < found_count && count < max - 3; i++) {
        items[count++] = (struct gui_item){ .name = launchables[found[i]].label, .role = GUI_ROLE_MENU_ITEM,
            .action = ACTION(A_LAUNCH, found[i]), .x = left + i % START_COLUMNS * START_CELL_W + 4,
            .y = y + START_TOP + i / START_COLUMNS * START_CELL_H + 2, .w = START_CELL_W - 8, .h = START_CELL_H - 4 };
    }
    static const struct { const char *name; int action, w; } ends[3] = {
        { "Lock", ACTION(A_LOCK, 0), 84 }, { "Restart", ACTION(A_RESTART, 0), 100 }, { "Turn off", ACTION(A_POWER_OFF, 0), 104 },
    };
    int at = x + START_W - 24 - 84 - 100 - 104 - 8;
    for (int i = 0; i < 3; i++) {
        items[count++] = (struct gui_item){ .name = ends[i].name, .role = GUI_ROLE_MENU_ITEM, .action = ends[i].action,
            .x = at, .y = y + start_h() - START_BOTTOM + 15, .w = ends[i].w, .h = 42 };
        at += ends[i].w + 4;
    }
    return count;
}

void start_open(void) {
    query[0] = '\0';
    search();
    start_open_now = true;
    start_closing = false;
    start_anim_start = now_ms;
    request_redraw();
}

void start_close(void) {
    if (!start_open_now || start_closing) return;
    start_closing = true;
    start_anim_start = now_ms;
    request_redraw();
}

bool start_is_open(void) {
    return start_open_now && !start_closing;
}

bool start_animating(void) {
    if (!start_open_now) return false;
    if (now_ms - start_anim_start < START_ANIM_MS) return true;
    if (start_closing) {           // finished closing
        start_open_now = false;
        start_closing = false;
        request_redraw();
    }
    return false;
}

bool start_contains(int x, int y) {
    return start_is_open() && x >= start_x() && x < start_x() + START_W && y >= start_y() && y < start_y() + start_h();
}

void shell_draw_start(int focus, int hovered) {
    if (!start_open_now) return;
    int progress = (int)((now_ms - start_anim_start) * 1000 / START_ANIM_MS);
    if (progress > 1000) progress = 1000;
    int amount = gui_ease_out(progress);
    if (start_closing) amount = 1000 - amount;
    int slide = (1000 - amount) * 56 / 1000;   // slides up as it opens
    int alpha = amount * 255 / 1000;
    if (alpha <= 0) return;

    int x = start_x(), y = start_y() + slide, h = start_h();
    if (alpha > 200) gui_shadow(&screen, x, y, START_W, h, 28);
    glass_draw(&screen, x, y, START_W, h, 12, alpha);
    if (alpha < 130) return;   // too faint to show details yet
    gui_outline(&screen, x, y, START_W, h, 12, 1, theme->panel_border);
    int bar = y + h - START_BOTTOM;
    gui_fill_alpha(&screen, x + 1, bar, START_W - 2, 1, theme->text, 24);

    // Your initial and your name.
    char initial[2] = { user_name[0] != '\0' ? user_name[0] : 'A', '\0' };
    if (initial[0] >= 'a' && initial[0] <= 'z') initial[0] = (char)(initial[0] - 'a' + 'A');
    gui_circle(&screen, x + 44, bar + START_BOTTOM / 2, 17, theme->accent);
    gui_text_bold(&screen, x + 44 - gui_text_bold_width(initial, 1) / 2, bar + START_BOTTOM / 2 - 8, initial, on_accent(), 1);
    text_fitted(&screen, x + 72, bar + START_BOTTOM / 2 - 8, 190, user_name[0] != '\0' ? user_name : "Welcome", theme->text, 1);

    struct gui_item items[MAX_LAUNCHABLES + 4];
    int count = start_items(items, MAX_LAUNCHABLES + 4);
    if (found_count == 0) gui_text_centered(&screen, x + START_W / 2, y + START_TOP + 60, "No apps match that.", theme->text_dim, 1);
    for (int i = 0; i < count; i++) {
        struct gui_item *it = &items[i];
        int iy = it->y + slide, kind = ACTION_KIND(it->action);
        if (kind == A_SEARCH) {
            gui_rounded(&screen, it->x, iy, it->w, it->h, 21, theme->background);
            gui_outline(&screen, it->x, iy, it->w, it->h, 21, i == focus ? 2 : 1, i == focus ? theme->accent : theme->panel_border);
            icon_draw(&screen, ICON_SEARCH, it->x + 14, iy + 12, 18);
            gui_text(&screen, it->x + 44, iy + 13, query[0] ? query : "Type to search", query[0] ? theme->text : theme->text_dim, 1);
            if (i == focus && now_ms % 1060 < 600) gui_fill(&screen, it->x + 45 + gui_text_width(query, 1), iy + 12, 2, 18, theme->accent);
            continue;
        }
        bool best = query[0] != '\0' && focus == 0 && i == 1 && kind == A_LAUNCH;      // what Enter would open
        int lit = glide(0x57A00u + (uint32_t)it->action * 3u, i == focus || i == hovered || best ? 255 : 0);
        if (lit > 0) gui_rounded_alpha(&screen, it->x, iy, it->w, it->h, 8, theme->text, lit * 26 / 255);
        if (kind == A_LAUNCH) {
            icon_draw(&screen, launchables[ACTION_INDEX(it->action)].icon, it->x + (it->w - 48) / 2, iy + 14 - lit * 2 / 255, 48);
            int width = gui_text_width(it->name, 1);
            text_fitted(&screen, it->x + (width < it->w ? (it->w - width) / 2 : 0), iy + 72, it->w, it->name, theme->text, 1);
        } else {
            icon_draw(&screen, kind == A_LOCK ? ICON_LOCK : (kind == A_RESTART ? ICON_RESTART : ICON_POWER), it->x + 10, iy + 11, 20);
            gui_text(&screen, it->x + 38, iy + 13, it->name, theme->text, 1);
        }
        if (i == focus) draw_focus_ring(&screen, it->x, iy, it->w, it->h, 8);
    }
}

// ---- Quick settings ----
// A panel above the clock with the things you change most: toggles for
// the screen reader, dark mode, a big pointer and the 24-hour clock, and
// sliders for volume and speech speed.

#define QUICK_W 372
#define QUICK_H 384
#define QUICK_ANIM_MS 170

enum { Q_SPEECH, Q_DARK, Q_POINTER, Q_CLOCK, Q_VOLUME, Q_SPEED, Q_ALL_SETTINGS };

static bool quick_open_now = false;
static bool quick_closing = false;
static uint64_t quick_anim_start = 0;
static char volume_text[24], speed_text[24];

static int quick_x(void) { return screen.width - QUICK_W - 8; }
static int quick_y(void) { return screen.height - TASKBAR_H - 8 - QUICK_H; }

int quick_items(struct gui_item *items, int max) {
    (void)max;
    int x = quick_x() + 16, y = quick_y() + 52;
    int tile_w = (QUICK_W - 48) / 2, tile_h = 60;
    struct { const char *name; bool on; } tiles[4] = {
        { "Screen reader", speech_on() },
        { "Dark mode", !light_mode },
        { "Large pointer", mouse_size > 0 },
        { "24-hour clock", clock_24h },
    };
    int count = 0;
    for (int i = 0; i < 4; i++) {
        items[count++] = (struct gui_item){ .name = tiles[i].name, .role = GUI_ROLE_SWITCH,
            .action = ACTION(A_QUICK, i), .checked = tiles[i].on,
            .x = x + (i % 2) * (tile_w + 16), .y = y + (i / 2) * (tile_h + 12), .w = tile_w, .h = tile_h };
    }
    volume_text[0] = '\0';
    text_append_number(volume_text, volume_level(), sizeof(volume_text));
    text_append(volume_text, "%", sizeof(volume_text));
    speed_text[0] = '\0';
    text_append_number(speed_text, speech_speed(), sizeof(speed_text));
    text_append(speed_text, "%", sizeof(speed_text));
    int slider_y = y + 2 * (tile_h + 12) + 26;
    items[count++] = (struct gui_item){ .name = "Volume", .role = GUI_ROLE_SLIDER,
        .action = ACTION(A_QUICK, Q_VOLUME), .value = volume_text,
        .x = x, .y = slider_y, .w = QUICK_W - 32, .h = 30 };
    items[count++] = (struct gui_item){ .name = "Speech speed", .role = GUI_ROLE_SLIDER,
        .action = ACTION(A_QUICK, Q_SPEED), .value = speed_text,
        .x = x, .y = slider_y + 54, .w = QUICK_W - 32, .h = 30 };
    items[count++] = (struct gui_item){ .name = "All settings", .role = GUI_ROLE_BUTTON,
        .action = ACTION(A_QUICK, Q_ALL_SETTINGS),
        .x = x, .y = quick_y() + QUICK_H - 50, .w = 140, .h = 36 };
    return count;
}

void quick_choose(int index) {
    switch (index) {
    case Q_SPEECH:  apply_speech(!speech_on()); break;
    case Q_DARK:    apply_theme(!light_mode); break;
    case Q_POINTER: apply_mouse_size(mouse_size > 0 ? 0 : 1); break;
    case Q_CLOCK:   apply_clock_24h(!clock_24h); break;
    case Q_VOLUME:
        if (slider_click >= 0) apply_volume((slider_click + 5) / 10);
        else if (slider_step != 0) apply_volume(volume_level() + slider_step * 5);
        break;
    case Q_SPEED:
        if (slider_click >= 0) apply_speech_speed(50 + slider_click * 250 / 1000);
        else if (slider_step != 0) apply_speech_speed(speech_speed() + slider_step * 10);
        break;
    case Q_ALL_SETTINGS:
        quick_close();
        open_window(WIN_SETTINGS);
        break;
    }
    request_redraw();
}

void quick_open(void) {
    quick_open_now = true;
    quick_closing = false;
    quick_anim_start = now_ms;
    request_redraw();
}

void quick_close(void) {
    if (!quick_open_now || quick_closing) return;
    quick_closing = true;
    quick_anim_start = now_ms;
    request_redraw();
}

bool quick_is_open(void) {
    return quick_open_now && !quick_closing;
}

bool quick_animating(void) {
    if (!quick_open_now) return false;
    if (now_ms - quick_anim_start < QUICK_ANIM_MS) return true;
    if (quick_closing) {
        quick_open_now = false;
        quick_closing = false;
        request_redraw();
    }
    return false;
}

bool quick_contains(int x, int y) {
    return quick_is_open() && x >= quick_x() && x < quick_x() + QUICK_W && y >= quick_y() && y < quick_y() + QUICK_H;
}

void shell_draw_quick(int focus, int hovered) {
    if (!quick_open_now) return;
    int progress = (int)((now_ms - quick_anim_start) * 1000 / QUICK_ANIM_MS);
    if (progress > 1000) progress = 1000;
    int amount = gui_ease_out(progress);
    if (quick_closing) amount = 1000 - amount;
    int slide = (1000 - amount) * 56 / 1000;
    int alpha = amount * 255 / 1000;
    if (alpha <= 0) return;

    int x = quick_x(), y = quick_y() + slide;
    if (alpha > 200) gui_shadow(&screen, x, y, QUICK_W, QUICK_H, 28);
    glass_draw(&screen, x, y, QUICK_W, QUICK_H, 12, alpha);
    if (alpha < 130) return;
    gui_outline(&screen, x, y, QUICK_W, QUICK_H, 12, 1, theme->panel_border);

    gui_text_bold(&screen, x + 16, y + 18, "Quick settings", theme->text, 1);
    struct gui_item items[12];
    int count = quick_items(items, 12);
    for (int i = 0; i < count; i++) {
        struct gui_item *it = &items[i];
        int iy = it->y + slide;
        if (it->role == GUI_ROLE_SWITCH) {
            int on = glide(0x90000u + (uint32_t)it->action, it->checked ? 255 : 0), lit = glide(0x91000u + (uint32_t)it->action, i == hovered ? 255 : 0);
            uint32_t rest = gui_blend(theme->panel, theme->text, 18 + lit * 20 / 255);
            uint32_t ink = gui_blend(theme->text, on_accent(), on);
            gui_rounded(&screen, it->x, iy, it->w, it->h, 9, gui_blend(rest, gui_blend(theme->accent, 0xFFFFFF, lit * 40 / 255), on));
            if (on < 128) gui_outline(&screen, it->x, iy, it->w, it->h, 9, 1, gui_blend(theme->panel, theme->text, 40));
            gui_text_bold(&screen, it->x + 14, iy + 12, it->name, ink, 1);
            gui_text(&screen, it->x + 14, iy + 33, it->checked ? "On" : "Off", ink, 1);
            if (i == focus) gui_outline(&screen, it->x - 3, iy - 3, it->w + 6, it->h + 6, 12, 2, theme->accent);
        } else if (it->role == GUI_ROLE_SLIDER) {
            int permille = ACTION_INDEX(it->action) == Q_VOLUME ? volume_level() * 10
                                                               : (speech_speed() - 50) * 1000 / 250;
            struct gui_item moved = *it;
            moved.y = iy;
            draw_slider(&screen, &moved, permille, i == focus, i == hovered);
        } else {
            struct gui_item moved = *it;
            moved.y = iy;
            draw_window_item(&screen, &moved, i == focus, i == hovered);
        }
    }
}

// ---- Notifications ("toasts") ----

#define TOAST_W 380
#define TOAST_H 76
#define TOAST_IN_MS 320
#define TOAST_STAY_MS 4200

static char toast_text[96];
static uint64_t toast_start = 0;
static bool toast_on = false;

void toast_show(const char *text) {
    text_copy(toast_text, text, sizeof(toast_text));
    toast_start = now_ms;
    toast_on = true;
    gui_line_start();
    gui_line_add("Notification: ");
    gui_line_add(text);
    gui_line_say();
    request_redraw();
}

bool toast_active(void) {
    if (toast_on && now_ms - toast_start > TOAST_IN_MS * 2 + TOAST_STAY_MS) {
        toast_on = false;
        request_redraw();
    }
    return toast_on;
}

void toast_draw(void) {
    if (!toast_active()) return;
    uint64_t t = now_ms - toast_start;
    int shown;  // 0 = hidden off the right edge, 1000 = fully in
    if (t < TOAST_IN_MS) shown = gui_ease_out((int)(t * 1000 / TOAST_IN_MS));
    else if (t < TOAST_IN_MS + TOAST_STAY_MS) shown = 1000;
    else shown = 1000 - gui_ease_out((int)((t - TOAST_IN_MS - TOAST_STAY_MS) * 1000 / TOAST_IN_MS));
    int x = screen.width - (TOAST_W + 16) * shown / 1000;
    int y = screen.height - TASKBAR_H - TOAST_H - 16;
    gui_shadow(&screen, x, y, TOAST_W, TOAST_H, 22);
    glass_draw(&screen, x, y, TOAST_W, TOAST_H, 10, 255);
    gui_outline(&screen, x, y, TOAST_W, TOAST_H, 10, 1, theme->panel_border);
    icon_draw(&screen, ICON_LOGO, x + 14, y + 14, 48);
    gui_text_bold(&screen, x + 76, y + 14, "AREOS", theme->accent, 1);
    gui_text_wrapped(&screen, x + 76, y + 35, TOAST_W - 90, toast_text, theme->text, 1);
}

void shell_init(void) {
    search();
    update_clock();
}
