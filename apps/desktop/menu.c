// menu.c - the little menu that opens when you right-click something.
//
// Its entries are ordinary actions, the same ones buttons use, so choosing one
// does exactly what the button would. Shift+F10 opens it from the keyboard.

#include "desktop.h"

#define ROW 34
#define EDGE 6

static struct menu_entry entries[MENU_MOST];
static int count = 0;
static bool open_now = false;
static int left, top, width;
static uint64_t opened_at = 0;
#define APPEAR_MS 130

void menu_open(const struct menu_entry *list, int n, int x, int y) {
    count = 0;
    width = 160;
    for (int i = 0; i < n && i < MENU_MOST; i++) {
        entries[count++] = list[i];
        int w = gui_text_width(list[i].label, 1) + 48;
        if (w > width) width = w;
    }
    if (count == 0) return;
    int height = count * ROW + EDGE * 2;
    left = x + width > screen.width - 4 ? x - width : x;
    top = y + height > screen.height - TASKBAR_H - 4 ? y - height : y;
    if (left < 4) left = 4;
    if (top < 4) top = 4;
    open_now = true;
    opened_at = now_ms;
    request_redraw();
}

void menu_close(void) {
    open_now = false;
    request_redraw();
}

bool menu_animating(void) { return open_now && motion_on && now_ms - opened_at < APPEAR_MS; }
bool menu_is_open(void) { return open_now; }

bool menu_contains(int x, int y) {
    return open_now && x >= left && x < left + width && y >= top && y < top + count * ROW + EDGE * 2;
}

int menu_items(struct gui_item *items, int max) {
    int n = 0;
    for (; n < count && n < max; n++) {
        items[n] = (struct gui_item){ .name = entries[n].label, .role = GUI_ROLE_MENU_ITEM, .action = entries[n].action,
            .disabled = entries[n].disabled, .x = left + EDGE, .y = top + EDGE + n * ROW, .w = width - EDGE * 2, .h = ROW };
    }
    return n;
}

void menu_draw(int focus, int hovered) {
    if (!open_now) return;
    int height = count * ROW + EDGE * 2;
    if (menu_animating()) {       // it grows downwards while its contents wait
        int t = gui_ease_out((int)(now_ms - opened_at) * 1000 / APPEAR_MS);
        glass_draw(&screen, left, top, width, height / 2 + height * t / 2000, 9, 90 + t * 165 / 1000);
        if (t < 700) return;
    }
    gui_shadow(&screen, left, top, width, height, 16);
    glass_draw(&screen, left, top, width, height, 9, 255);
    gui_outline(&screen, left, top, width, height, 9, 1, theme->panel_border);
    struct gui_item items[MENU_MOST];
    menu_items(items, MENU_MOST);
    for (int i = 0; i < count; i++) {
        struct gui_item *it = &items[i];
        if (i == focus || i == hovered) gui_rounded(&screen, it->x, it->y + 1, it->w, it->h - 2, 6, i == focus ? theme->selected : theme->hover);
        gui_text(&screen, it->x + 14, it->y + 9, it->name, it->disabled ? theme->text_dim : theme->text, 1);
    }
}
