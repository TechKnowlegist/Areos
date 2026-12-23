// lock.c - the lock screen, and choosing a password for it.
//
// The lock screen shows the time, and any key or a click opens it. If you've set
// a password, it asks for that first.
//
// The password itself is never stored. We keep a "hash": the password mixed with
// some random bytes and scrambled twenty thousand times (this is called PBKDF2).
// It can't be turned back into the password, but scrambling what you type the
// same way gives the same answer, so we can tell if it matches. Doing it so many
// times makes guessing slow.
//
// It keeps people out of your desktop. It does NOT scramble your files: someone
// who can read AREOS's disk some other way can still read them.

#include "desktop.h"
#include "browser_tls.h"
#include "bearssl.h"

#define SCRAMBLES 20000
#define PASSWORD_MAX 64
#define TRIES 5
#define WAIT_MS 15000

enum state { OPEN, LOCKED, ASK, ASK_CURRENT, ASK_NEW, ASK_AGAIN };
enum { FIELD, B_GO, B_CANCEL, B_REMOVE };

static enum state state = OPEN;
static char typed[PASSWORD_MAX + 1], first_time[PASSWORD_MAX + 1], dots[PASSWORD_MAX * 3 + 1];
static int typed_length = 0;
static const char *message = "";
static int wrong = 0;
static uint64_t wait_until = 0;
static struct gui_item items[4];
static int count = 0, focus = 0, hovered = -1;
static void (*when_done)(void) = NULL;

static struct gui_canvas curtain;           // the lock screen's own picture, so it can slide away
static uint64_t opened_at = 0;              // when it started sliding
static bool sliding = false;
#define SLIDE_MS 420

// ---- The password ----

static void wipe(void *memory, size_t size) {      // so the password doesn't linger in memory
    volatile unsigned char *bytes = memory;
    while (size-- > 0) *bytes++ = 0;
}

static void forget_typing(void) {
    wipe(typed, sizeof(typed));
    typed_length = 0;
}

static void scramble(const char *password, const uint64_t salt[2], uint64_t out[4]) {
    br_hmac_key_context key;
    br_hmac_context hmac;
    unsigned char block[32], total[32];
    br_hmac_key_init(&key, &br_sha256_vtable, password, (size_t)text_length(password));
    br_hmac_init(&hmac, &key, 0);
    br_hmac_update(&hmac, salt, 16);
    br_hmac_update(&hmac, "\0\0\0\1", 4);
    br_hmac_out(&hmac, block);
    for (int i = 0; i < 32; i++) total[i] = block[i];
    for (int n = 1; n < SCRAMBLES; n++) {
        br_hmac_init(&hmac, &key, 0);
        br_hmac_update(&hmac, block, 32);
        br_hmac_out(&hmac, block);
        for (int i = 0; i < 32; i++) total[i] ^= block[i];
    }
    for (int i = 0; i < 4; i++) {
        out[i] = 0;
        for (int b = 0; b < 8; b++) out[i] |= (uint64_t)total[i * 8 + b] << (b * 8);
    }
    wipe(&key, sizeof(key));
    wipe(block, sizeof(block));
}

static uint64_t kept(int i) { return areos_setting_get(AREOS_SETTING_LOCK_FIRST + i); }

bool lock_has_password(void) {
    return (kept(2) | kept(3) | kept(4) | kept(5)) != 0;
}

static bool matches(const char *password) {
    uint64_t salt[2] = { kept(0), kept(1) }, hash[4], different = 0;
    scramble(password, salt, hash);
    for (int i = 0; i < 4; i++) different |= hash[i] ^ kept(2 + i);
    return different == 0;
}

static void set_password(const char *password) {     // "" removes it
    uint64_t salt[2] = { 0, 0 }, hash[4] = { 0, 0, 0, 0 };
    if (password[0] != '\0') {
        tls_random(salt, sizeof(salt));
        scramble(password, salt, hash);
    }
    for (int i = 0; i < 2; i++) areos_setting_set(AREOS_SETTING_LOCK_FIRST + i, salt[i]);
    for (int i = 0; i < 4; i++) areos_setting_set(AREOS_SETTING_LOCK_FIRST + 2 + i, hash[i]);
}

// ---- What's on the screen ----

static const char *title(void) {
    switch (state) {
    case ASK:         return user_name[0] ? user_name : "Welcome back";
    case ASK_CURRENT: return "Your password now";
    case ASK_NEW:     return lock_has_password() ? "Change your password" : "Set a password";
    default:          return "Type it again";
    }
}

static const char *hint(void) {
    return state == ASK || state == ASK_CURRENT ? "Password" : (state == ASK_NEW ? "New password" : "The same password");
}

static void build(void) {
    count = 0;
    if (state == OPEN || state == LOCKED) return;
    int w = 340, x = (screen.width - w) / 2, y = screen.height / 2 + 40;
    dots[0] = '\0';
    for (int i = 0; i < typed_length; i++) text_append(dots, "\u2022", sizeof(dots));
    items[count++] = (struct gui_item){ .name = hint(), .role = GUI_ROLE_TEXT_FIELD, .action = FIELD, .x = x, .y = y, .w = w, .h = 42 };
    items[count++] = (struct gui_item){ .name = state == ASK ? "Unlock" : (state == ASK_AGAIN ? "Save password" : "Next"),
        .role = GUI_ROLE_BUTTON, .action = B_GO, .x = x + w / 2 + 5, .y = y + 56, .w = w / 2 - 5, .h = 40 };
    items[count++] = (struct gui_item){ .name = state == ASK ? "Back" : "Cancel", .role = GUI_ROLE_BUTTON, .action = B_CANCEL,
        .x = x, .y = y + 56, .w = w / 2 - 5, .h = 40 };
    if (state == ASK_NEW && lock_has_password()) {
        items[count++] = (struct gui_item){ .name = "Remove password", .role = GUI_ROLE_BUTTON, .action = B_REMOVE, .x = x, .y = y + 106, .w = w, .h = 40 };
    }
    if (focus >= count) focus = 0;
}

static void go_to(enum state next, const char *say) {
    state = next;
    forget_typing();
    message = "";
    focus = 0;
    hovered = -1;
    build();
    gui_line_start();
    gui_line_add(title());
    gui_line_add(". ");
    gui_line_add(say);
    gui_line_say();
    gui_announce_item(&items[0], 1, count, detailed);
    request_redraw();
}

static void complain(const char *text) {
    message = text;
    forget_typing();
    gui_announce(text);
    request_redraw();
}

static void finish(void) {
    void (*done)(void) = when_done;
    state = OPEN;
    forget_typing();
    wipe(first_time, sizeof(first_time));
    when_done = NULL;
    request_redraw();
    if (done != NULL) done();
}

// ---- Locking and unlocking ----

bool lock_active(void) { return state != OPEN; }

void lock_screen(void) {
    if (menu_is_open()) menu_close();
    if (start_is_open()) start_close();
    if (quick_is_open()) quick_close();
    state = LOCKED;
    sliding = false;
    wrong = 0;
    forget_typing();
    areos_speech_stop();
    struct gui_item bar[20];
    int n = taskbar_items(bar, 20);
    gui_line_start();
    gui_line_add("Lock screen. ");
    gui_line_add(bar[n - 1].name);       // the clock
    gui_line_add(lock_has_password() ? ". Press any key, then type your password." : ". Press any key or click to open AREOS.");
    gui_line_say();
    request_redraw();
}

static void unlock(void) {
    state = OPEN;
    forget_typing();
    sliding = motion_on;
    opened_at = now_ms;
    request_redraw();
    desktop_enter(false);
}

void lock_change_password(void (*done)(void)) {
    when_done = done;
    if (lock_has_password()) go_to(ASK_CURRENT, "Type the password you have now.");
    else go_to(ASK_NEW, "Type a new password, then press Enter. Escape cancels.");
}

static void go(void) {
    if (now_ms < wait_until) { complain("Too many tries. Wait a few seconds."); return; }
    switch (state) {
    case ASK: case ASK_CURRENT:
        if (!matches(typed)) {
            if (++wrong >= TRIES) {
                wrong = 0;
                wait_until = now_ms + WAIT_MS;
                complain("Too many tries. Wait 15 seconds, then try again.");
            } else complain("That's not it. Try again.");
            return;
        }
        wrong = 0;
        if (state == ASK) unlock();
        else go_to(ASK_NEW, "Type a new password, then press Enter. Escape cancels.");
        return;
    case ASK_NEW:
        if (typed_length == 0) { complain("Type a password first, or cancel."); return; }
        text_copy(first_time, typed, sizeof(first_time));
        go_to(ASK_AGAIN, "Type the same password again, to be sure.");
        return;
    case ASK_AGAIN:
        if (!text_equal(first_time, typed)) {
            wipe(first_time, sizeof(first_time));
            go_to(ASK_NEW, "");
            complain("Those two didn't match. Start again.");
            return;
        }
        set_password(typed);
        gui_announce("Password saved. AREOS asks for it on the lock screen.");
        finish();
        return;
    default:
        return;
    }
}

static void press(int action) {
    if (action == B_GO) go();
    else if (action == B_CANCEL) {
        if (state == ASK) lock_screen();
        else { gui_announce("Cancelled. Nothing changed."); finish(); }
    } else if (action == B_REMOVE) {
        set_password("");
        gui_announce("Password removed.");
        finish();
    }
}

void lock_key(struct areos_key_event *e) {
    if (e->key == AREOS_KEY_SHIFT) { shift_held = e->pressed; return; }
    if (e->key == AREOS_KEY_CTRL) { ctrl_held = e->pressed; return; }
    if (e->key == AREOS_KEY_ALT) { alt_held = e->pressed; return; }
    if (!e->pressed || ctrl_held || alt_held) return;
    if (state == LOCKED) {
        if (!lock_has_password()) { unlock(); return; }
        go_to(ASK, "Type your password, then press Enter.");
        return;       // this key only woke it up: it isn't part of the password
    }
    build();
    if (e->key == AREOS_KEY_ESCAPE) { press(B_CANCEL); return; }
    if (e->key == AREOS_KEY_TAB) {
        focus = (focus + (shift_held ? count - 1 : 1)) % count;
        gui_announce_item(&items[focus], focus + 1, count, detailed);
        request_redraw();
        return;
    }
    if (focus == FIELD) {
        if (e->key == AREOS_KEY_ENTER) { go(); return; }
        if (e->key == AREOS_KEY_BACKSPACE) {
            if (typed_length > 0) { typed[--typed_length] = '\0'; gui_echo_backspace(); }
        } else if (e->character >= 32 && e->character <= 126 && typed_length < PASSWORD_MAX) {
            typed[typed_length++] = e->character;
            typed[typed_length] = '\0';
            gui_echo_char('*');       // never the letter itself: someone may be listening
        }
        message = "";
        request_redraw();
    } else if (e->key == AREOS_KEY_ENTER || e->key == AREOS_KEY_SPACE) press(items[focus].action);
}

static int item_under(void) {
    build();
    for (int i = 0; i < count; i++) {
        if (mouse_x >= items[i].x && mouse_x < items[i].x + items[i].w && mouse_y >= items[i].y && mouse_y < items[i].y + items[i].h) return i;
    }
    return -1;
}

void lock_mouse_move(void) {
    int under = item_under();
    if (under == hovered) return;
    hovered = under;
    if (under >= 0) gui_announce(items[under].name);
    request_redraw();
}

void lock_click(void) {
    if (state == LOCKED) {
        if (!lock_has_password()) unlock();
        else go_to(ASK, "Type your password, then press Enter.");
        return;
    }
    int under = item_under();
    if (under < 0) return;
    focus = under;
    if (under == FIELD) gui_announce_item(&items[0], 1, count, detailed);
    else press(items[under].action);
    request_redraw();
}

// ---- Drawing ----

bool lock_animating(void) {
    if (sliding && now_ms - opened_at >= SLIDE_MS) { sliding = false; request_redraw(); }
    return sliding;
}

static void paint(struct gui_canvas *c, enum state look) {
    wallpaper_draw(c);
    bool asking = look != LOCKED && look != OPEN;
    int blur = glide(0x10C4, asking ? 255 : 0);       // the picture blurs as the password box appears
    if (blur > 0 && glass.pixels != NULL) gui_blit_part(c, 0, 0, c->width, c->height, &glass, 0, 0, 0, blur);
    int middle = c->width / 2;

    if (blur < 250) {
        struct areos_date_time t = areos_date_time();
        static const char *const days[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
        static const char *const months[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
        static const int offsets[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
        int month = t.month >= 1 && t.month <= 12 ? t.month - 1 : 0, year = t.year - (month < 2 ? 1 : 0);
        int day = (year + year / 4 - year / 100 + year / 400 + offsets[month] + t.day) % 7;
        char clock[16] = "", date[64];
        int hour = clock_24h ? t.hour : (t.hour % 12 == 0 ? 12 : t.hour % 12);
        if (clock_24h && hour < 10) text_append(clock, "0", sizeof(clock));
        text_append_number(clock, hour, sizeof(clock));
        text_append(clock, t.minute < 10 ? ":0" : ":", sizeof(clock));
        text_append_number(clock, t.minute, sizeof(clock));
        text_copy(date, days[day], sizeof(date));
        text_append(date, ", ", sizeof(date));
        text_append(date, months[month], sizeof(date));
        text_append(date, " ", sizeof(date));
        text_append_number(date, t.day, sizeof(date));
        uint32_t ink = gui_blend(light_mode ? 0x0A0F14 : 0xFFFFFF, theme->panel, blur);
        int rise = blur / 8;
        gui_text_bold(c, middle - gui_text_bold_width(clock, 8) / 2, 120 - rise, clock, ink, 8);
        gui_text(c, middle - gui_text_width(date, 2) / 2, 252 - rise, date, ink, 2);
        const char *how = lock_has_password() ? "Press any key to unlock" : "Press any key or click to open";
        gui_text(c, middle - gui_text_width(how, 1) / 2, c->height - 60 + rise, how, ink, 1);
    }
    if (!asking || blur < 120) return;
    build();
    int y = screen.height / 2;
    icon_draw(c, look == ASK ? ICON_LOGO : ICON_LOCK, middle - 48, y - 150, 96);
    gui_text_bold(c, middle - gui_text_bold_width(title(), 2) / 2, y - 40, title(), theme->text, 2);
    if (message[0] != '\0') gui_text(c, middle - gui_text_width(message, 1) / 2, y + 8, message, 0xFF8A80, 1);
    else if (look == ASK_NEW) {
        const char *note = "This keeps people out of your desktop. It doesn't scramble your files.";
        gui_text(c, middle - gui_text_width(note, 1) / 2, y + 8, note, theme->text_dim, 1);
    }
    draw_text_field(c, items[0].x, items[0].y, items[0].w, items[0].h, dots, hint(), focus == 0, false);
    for (int i = 1; i < count; i++) {
        if (items[i].action == B_GO) draw_main_button(c, &items[i], i == focus, i == hovered);
        else draw_window_item(c, &items[i], i == focus, i == hovered);
    }
}

void lock_draw(void) {
    if (state != OPEN) { paint(&screen, state); return; }
    if (!lock_animating()) return;
    // Unlocked: the lock screen slides up off the desktop, faster and faster.
    if (curtain.pixels == NULL) {
        curtain.width = screen.width;
        curtain.height = screen.height;
        curtain.pixels = areos_more_memory((size_t)screen.width * (size_t)screen.height * 4);
        if (curtain.pixels == NULL) { sliding = false; return; }
    }
    int t = (int)(now_ms - opened_at) * 1000 / SLIDE_MS;
    if (t < 60 || curtain.pixels[0] == 0) paint(&curtain, LOCKED);
    gui_blit(&screen, 0, -(int)((int64_t)screen.height * t / 1000 * t / 1000), &curtain);
}
