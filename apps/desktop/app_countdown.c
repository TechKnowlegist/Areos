// app_countdown.c - the Countdown window: pick a time, launch, and watch the rocket go.
// (The original, a text program, is still there: type countdown at the command line.)

#include "desktop.h"

enum { LAUNCH, TIMES };

#define TIME_COUNT 5
static const int times[TIME_COUNT] = { 5, 10, 30, 60, 300 };
static const char *const time_names[TIME_COUNT] = { "5 seconds", "10 seconds", "30 seconds", "1 minute", "5 minutes" };
static int chosen = 1;

static bool counting = false, flown = false;
static uint64_t ends_at = 0, flew_at = 0;
static int last_said = 0;

#define FLIGHT_MS 1600

static int left(void) {
    if (!counting) return times[chosen];
    return now_ms >= ends_at ? 0 : (int)((ends_at - now_ms + 999) / 1000);
}

static int build(struct gui_item *items, int max) {
    (void)max;
    items[0] = (struct gui_item){ .name = counting ? "Stop" : (flown ? "Launch again" : "Launch"), .role = GUI_ROLE_BUTTON,
        .action = ACTION(A_CONTENT, LAUNCH), .x = 24, .y = content_h - 62, .w = 180, .h = 40 };
    for (int i = 0; i < TIME_COUNT; i++) {
        items[1 + i] = (struct gui_item){ .name = time_names[i], .role = GUI_ROLE_RADIO, .action = ACTION(A_CONTENT, TIMES + i),
            .checked = chosen == i, .disabled = counting, .x = 18, .y = 132 + i * 34, .w = 190, .h = 32 };
    }
    return 1 + TIME_COUNT;
}

static void draw(struct gui_canvas *c, struct gui_item *items, int count, int focus) {
    int seconds = flown ? 0 : left();
    char number[16] = "";
    if (seconds >= 60) {
        text_append_number(number, seconds / 60, sizeof(number));
        text_append(number, seconds % 60 < 10 ? ":0" : ":", sizeof(number));
        text_append_number(number, seconds % 60, sizeof(number));
    } else text_append_number(number, seconds, sizeof(number));
    gui_text_bold(c, 24, 22, flown ? "Liftoff!" : number, seconds <= 3 && counting ? 0xFFB347 : (flown ? theme->accent : theme->text), flown ? 3 : 5);

    // The launch pad, and the rocket on it (or on its way).
    int x = 236, w = content_w - x - 24, y = 24, h = content_h - 48;
    draw_card(c, x, y, w, h);
    gui_fill(c, x + 1, y + h - 34, w - 2, 2, theme->panel_border);
    struct gui_canvas pad = { c->pixels + (size_t)(y + 1) * (size_t)c->width, c->width, h - 2 };   // so it flies out of sight, not over the window
    int up = 0;
    if (flown) {
        int t = now_ms - flew_at >= FLIGHT_MS ? 1000 : (int)(now_ms - flew_at) * 1000 / FLIGHT_MS;
        up = t * t / 1000 * (h + 40) / 1000;
        if (t < 1000) {
            for (int i = 0; i < 5; i++) {        // smoke
                int r = 10 + i * 5 + t / 60;
                gui_rounded_alpha(&pad, x + w / 2 - r + (i - 2) * 16, h - 48 - r, r * 2, r * 2, r, theme->text, 60 - t * 60 / 1000);
            }
        }
    }
    if (up < h) {
        int shake = counting && seconds <= 3 ? (int)(now_ms / 40 % 3) - 1 : 0;
        icon_draw(&pad, ICON_COUNTDOWN, x + w / 2 - 48 + shake, h - 34 - 96 - up, 96);
    }
    for (int i = 0; i < count; i++) {
        if (i == 0 && !counting) draw_main_button(c, &items[i], i == focus, i == hovered_window_item);
        else draw_window_item(c, &items[i], i == focus, i == hovered_window_item);
    }
}

static bool key(struct areos_key_event *e, struct gui_item *items, int count, int *focus) {
    (void)e; (void)items; (void)count; (void)focus;
    return false;
}

static void choose(int index) {
    if (index >= TIMES) {
        if (!counting) { chosen = index - TIMES; flown = false; }
    } else if (counting) {
        counting = false;
        gui_announce("Stopped.");
    } else {
        counting = true;
        flown = false;
        ends_at = now_ms + (uint64_t)times[chosen] * 1000;
        last_said = times[chosen];
        gui_line_start();
        gui_line_add("Counting down from ");
        gui_line_add(time_names[chosen]);
        gui_line_add(".");
        gui_line_say();
    }
    request_redraw();
}

static void tick(void) {
    if (flown && now_ms - flew_at < FLIGHT_MS + 100) request_redraw();
    if (!counting) return;
    int seconds = left();
    if (seconds <= 3) request_redraw();          // it's shaking
    if (seconds == last_said) return;
    last_said = seconds;
    request_redraw();
    if (seconds == 0) {
        counting = false;
        flown = true;
        flew_at = now_ms;
        areos_speech_stop();
        // Watching it? Just say so. Somewhere else? Pop up a notification (which speaks too).
        if (window_top() == &windows[WIN_COUNTDOWN]) gui_announce("Liftoff! Next stop: Mars.");
        else toast_show("Liftoff! Next stop: Mars.");
    } else if (seconds <= 5 || seconds == 10 || seconds == 30 || seconds == 60) {
        gui_line_start();
        gui_line_add_number(seconds);
        gui_line_add(seconds > 5 ? " seconds left." : "");
        gui_line_say();
    }
}

const struct window_app app_countdown = {
    .title = "Countdown", .icon = ICON_COUNTDOWN, .width = 520, .height = 380,
    .build = build, .draw = draw, .key = key, .choose = choose, .tick = tick,
};
