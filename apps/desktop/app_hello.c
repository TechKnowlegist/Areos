// app_hello.c - the Hello window: the first AREOS app, as a window.
// (The original, a text program, is still there: type hello at the command line.)

#include "desktop.h"

enum { NAME, SAY_HELLO };

static char name[40];
static char greeting[80];

static int build(struct gui_item *items, int max) {
    (void)max;
    items[0] = (struct gui_item){ .name = "What's your name?", .role = GUI_ROLE_TEXT_FIELD, .action = ACTION(A_CONTENT, NAME),
        .value = name, .x = 24, .y = 150, .w = content_w - 48 - 130, .h = 38 };
    items[1] = (struct gui_item){ .name = "Say hello", .role = GUI_ROLE_BUTTON, .action = ACTION(A_CONTENT, SAY_HELLO),
        .x = content_w - 24 - 120, .y = 150, .w = 120, .h = 38 };
    return 2;
}

static void say_hello(void) {
    if (name[0] == '\0') text_copy(greeting, "Mysterious. I like it.", sizeof(greeting));
    else {
        text_copy(greeting, "Nice to meet you, ", sizeof(greeting));
        text_append(greeting, name, sizeof(greeting));
        text_append(greeting, "!", sizeof(greeting));
    }
    gui_announce(greeting);
    request_redraw();
}

static void draw(struct gui_canvas *c, struct gui_item *items, int count, int focus) {
    (void)count;
    icon_draw(c, ICON_HELLO, 24, 26, 72);
    gui_text_bold(c, 116, 28, "Hello!", theme->text, 2);
    gui_text_wrapped(c, 116, 66, content_w - 140, "This was the very first AREOS app.", theme->text_dim, 1);
    draw_window_item(c, &items[0], focus == 0, hovered_window_item == 0);
    draw_main_button(c, &items[1], focus == 1, hovered_window_item == 1);
    int shown = glide(0x4E110u, greeting[0] ? 255 : 0);
    if (greeting[0]) gui_text_bold(c, 24, 214, greeting, gui_blend(theme->panel, theme->accent, shown), 2);
}

static bool key(struct areos_key_event *e, struct gui_item *items, int count, int *focus) {
    (void)items; (void)count;
    if (*focus != NAME) return false;
    int length = text_length(name);
    if (e->key == AREOS_KEY_ENTER) { say_hello(); return true; }
    if (e->key == AREOS_KEY_BACKSPACE) {
        if (length > 0) { name[length - 1] = '\0'; gui_echo_backspace(); }
        return true;
    }
    if (e->character < 32 || e->character > 126 || ctrl_held || alt_held) return false;
    if (length < (int)sizeof(name) - 1) {
        name[length] = e->character;
        name[length + 1] = '\0';
        gui_echo_char(e->character);
    }
    return true;
}

static void choose(int index) {
    if (index == SAY_HELLO || click_x < 0) say_hello();
}

static void opened(void) {
    greeting[0] = '\0';
    gui_announce("Hello! This was the very first AREOS app. Type your name, then press Enter.");
}

const struct window_app app_hello = {
    .title = "Hello", .icon = ICON_HELLO, .width = 520, .height = 272,
    .build = build, .draw = draw, .key = key, .choose = choose, .opened = opened,
};
