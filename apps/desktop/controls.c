// controls.c - how buttons, switches, sliders, text boxes and tabs look.
//
// Every window, the launcher, quick settings and the setup screens draw their
// controls here, so they all match. Change one here and it changes everywhere.
//
// The rules: corners are rounded (RADIUS), the thing the keyboard is on has a
// ring in the accent colour, the thing under the mouse lights up gently, and
// something that's switched on is filled with the accent colour.

#include "desktop.h"

#define RADIUS 7

// A name for glide(), from where a control is and what it does. Controls in
// different windows can share an action number, so the window counts too.
static uint32_t name_of(const struct gui_canvas *c, const struct gui_item *it, int part) {
    return ((uint32_t)(uintptr_t)c->pixels >> 4) * 31u + (uint32_t)it->action * 2654435761u + (uint32_t)it->x * 7u + (uint32_t)part * 97u + 1u;
}

uint32_t on_accent(void) { return light_mode ? 0xFFFFFF : 0x06140E; }     // text on the accent colour

void draw_focus_ring(struct gui_canvas *c, int x, int y, int w, int h, int radius) {
    gui_outline(c, x - 1, y - 1, w + 2, h + 2, radius + 1, 2, theme->accent);
}

void draw_card(struct gui_canvas *c, int x, int y, int w, int h) {
    gui_rounded(c, x, y, w, h, 9, theme->background);
    gui_outline(c, x, y, w, h, 9, 1, theme->panel_border);
}

void draw_text_field(struct gui_canvas *c, int x, int y, int w, int h, const char *text, const char *hint,
                     bool focused, bool selected) {
    gui_rounded(c, x, y, w, h, RADIUS, theme->background);
    gui_outline(c, x, y, w, h, RADIUS, focused ? 2 : 1, focused ? theme->accent : theme->panel_border);
    int ty = y + (h - 16) / 2, room = w - 26;
    bool empty = text == NULL || text[0] == '\0';
    if (empty) {
        text_fitted(c, x + 12, ty, room, hint, theme->text_dim, 1);
        text = "";
    } else {
        while (text[0] != '\0' && gui_text_width(text, 1) > room) text++;      // show the end of long text
        if (selected) gui_rounded(c, x + 9, ty - 3, gui_text_width(text, 1) + 6, 22, 3, gui_blend(theme->background, theme->accent, 90));
        gui_text(c, x + 12, ty, text, theme->text, 1);
    }
    if (focused && !selected && now_ms % 1060 < 600) gui_fill(c, x + (empty ? 9 : 13) + gui_text_width(text, 1), ty - 1, 2, 18, theme->accent);
}

static void draw_switch(struct gui_canvas *c, const struct gui_item *it, int x, int y) {
    int on = glide(name_of(c, it, 2), it->checked ? 255 : 0);
    gui_rounded(c, x, y, 44, 22, 11, gui_blend(theme->background, theme->accent, on));
    if (on < 250) gui_outline(c, x, y, 44, 22, 11, 1, gui_blend(theme->text_dim, theme->accent, on));
    gui_circle(c, x + 11 + 22 * on / 255, y + 11, 6 + on / 128, gui_blend(theme->text_dim, on_accent(), on));
}

void draw_window_item(struct gui_canvas *c, const struct gui_item *it, bool focused, bool hovered) {
    uint32_t text = it->disabled ? gui_blend(theme->panel, theme->text_dim, 150) : theme->text;
    int text_y = it->y + (it->h - 16) / 2;
    int lit = glide(name_of(c, it, 0), hovered && !it->disabled ? 255 : 0);
    switch (it->role) {
    case GUI_ROLE_RADIO: {
        if (lit > 0) gui_rounded_alpha(c, it->x, it->y, it->w, it->h, RADIUS, theme->hover, lit);
        int on = glide(name_of(c, it, 1), it->checked ? 255 : 0);
        int x = it->x + 20, y = it->y + it->h / 2;
        gui_circle(c, x, y, 9, gui_blend(theme->background, theme->accent, on));
        if (on < 250) gui_ring(c, x, y, 9, 1, gui_blend(theme->text_dim, theme->accent, on));
        if (on > 20) gui_circle(c, x, y, 4 * on / 255, on_accent());
        gui_text(c, it->x + 42, text_y, it->name, text, 1);
        break;
    }
    case GUI_ROLE_SWITCH:
        if (lit > 0) gui_rounded_alpha(c, it->x, it->y, it->w, it->h, RADIUS, theme->hover, lit);
        gui_text(c, it->x + 12, text_y, it->name, text, 1);
        gui_text(c, it->x + it->w - 86, text_y, it->checked ? "On" : "Off", theme->text_dim, 1);
        draw_switch(c, it, it->x + it->w - 54, it->y + (it->h - 22) / 2);
        break;
    case GUI_ROLE_TAB: {
        int on = glide(name_of(c, it, 1), it->checked ? 255 : 0);
        if (lit > 0) gui_rounded_alpha(c, it->x, it->y, it->w, it->h, RADIUS, theme->hover, lit);
        if (on > 0) gui_rounded_alpha(c, it->x, it->y, it->w, it->h, RADIUS, theme->selected, on);
        int bar = (it->h - 22) * on / 255;
        if (bar > 2) gui_rounded(c, it->x, it->y + (it->h - bar) / 2, 3, bar, 1, theme->accent);
        gui_text(c, it->x + 16, text_y, it->name, text, 1);
        break;
    }
    case GUI_ROLE_TEXT_FIELD:
        draw_text_field(c, it->x, it->y, it->w, it->h, it->value, it->name, focused, false);
        return;
    default: {        // a button
        // `checked` buttons are pressed in, like the tool you're using in Paint.
        int on = glide(name_of(c, it, 1), it->checked ? 255 : 0);
        uint32_t rest = gui_blend(theme->panel, theme->text, light_mode ? 10 : 16);
        uint32_t fill = gui_blend(rest, gui_blend(theme->panel, theme->text, light_mode ? 24 : 36), lit);
        gui_rounded(c, it->x, it->y, it->w, it->h, RADIUS, gui_blend(fill, theme->accent, on));
        if (on < 128) gui_outline(c, it->x, it->y, it->w, it->h, RADIUS, 1, gui_blend(theme->panel, theme->text, light_mode ? 44 : 34));
        gui_text_centered(c, it->x + it->w / 2, text_y, it->name, gui_blend(text, on_accent(), on), 1);
        break;
    }
    }
    if (focused) draw_focus_ring(c, it->x, it->y, it->w, it->h, RADIUS);
}

// The button you'd usually press next, filled with the accent colour.
void draw_main_button(struct gui_canvas *c, const struct gui_item *it, bool focused, bool hovered) {
    int lit = glide(name_of(c, it, 0), hovered ? 255 : 0);
    gui_rounded(c, it->x, it->y, it->w, it->h, RADIUS, gui_blend(theme->accent, light_mode ? 0x000000 : 0xFFFFFF, lit * 40 / 255));
    gui_text_bold(c, it->x + (it->w - gui_text_bold_width(it->name, 1)) / 2, it->y + (it->h - 16) / 2, it->name, on_accent(), 1);
    if (focused) gui_outline(c, it->x - 4, it->y - 4, it->w + 8, it->h + 8, RADIUS + 4, 2, theme->accent);
}

// A slider: a track, the filled part up to the value, and a round knob. Its name goes above it.
void draw_slider(struct gui_canvas *c, const struct gui_item *it, int permille, bool focused, bool hovered) {
    gui_text(c, it->x, it->y - 20, it->name, theme->text, 1);
    if (it->value) gui_text(c, it->x + it->w - gui_text_width(it->value, 1), it->y - 20, it->value, theme->text_dim, 1);
    int lit = glide(name_of(c, it, 0), hovered || focused ? 255 : 0);
    int at = slider_held ? permille * 255 / 1000 : glide(name_of(c, it, 1), permille * 255 / 1000);
    int y = it->y + it->h / 2, knob = it->x + 10 + (it->w - 20) * (slider_held ? permille : at * 1000 / 255) / 1000;
    gui_rounded(c, it->x + 2, y - 2, it->w - 4, 4, 2, gui_blend(theme->panel, theme->text, 60));
    gui_rounded(c, it->x + 2, y - 2, knob - it->x, 4, 2, theme->accent);
    gui_circle(c, knob, y, 10, gui_blend(theme->panel, theme->text, 34));
    gui_ring(c, knob, y, 10, 1, gui_blend(theme->panel, theme->text, 70));
    gui_circle(c, knob, y, 5 + lit * 2 / 255, theme->accent);
    if (focused) draw_focus_ring(c, it->x - 4, it->y - 2, it->w + 8, it->h + 4, RADIUS);
}
