// doom_areos.c - Doom, meet AREOS.
//
// The engine folder is Doom itself (the "doomgeneric" version, made to be
// easy to move to new systems). It only asks for a handful of things: show
// this picture, what time is it, which keys moved. This file answers.
//
// Which game file is played:
//   1. the .wad you opened from Files, if you opened one
//   2. doom.wad, doom2.wad or doom1.wad in /Games/Doom, if you put one there
//   3. Freedoom, which comes with AREOS: free levels, monsters and weapons
//      made by volunteers, for Doom's engine

#include <stdio.h>
#include <string.h>
#include "areos.h"
#include "doomgeneric.h"
#include "doomkeys.h"
#include "doomtype.h"

#define SAVES "/Games/Doom"

extern boolean menuactive;

// ---- Pictures and time ----

void DG_Init(void) {
    uint32_t width, height;
    if (!areos_graphics_start(&width, &height)) {
        areos_print("Doom couldn't switch to graphics mode.\n");
        areos_exit(1);
    }
}
void DG_DrawFrame(void) { areos_graphics_draw(DG_ScreenBuffer, DOOMGENERIC_RESX, DOOMGENERIC_RESY); }
void DG_SleepMs(uint32_t ms) { areos_sleep_ms(ms); }
uint32_t DG_GetTicksMs(void) { return (uint32_t)areos_time_ms(); }
void DG_SetWindowTitle(const char *title) { (void)title; }

// ---- Keys ----

#define QUEUE 64
static struct { unsigned char key; bool pressed; } queue[QUEUE];
static unsigned queue_from, queue_to;

static void add(unsigned char key, bool pressed) {
    static bool held[256];
    if (key == 0 || (held[key] == pressed && !pressed)) return;
    held[key] = pressed;
    if (queue_to - queue_from < QUEUE) {
        queue[queue_to % QUEUE].key = key;
        queue[queue_to % QUEUE].pressed = pressed;
        queue_to++;
    }
}

static void add_key(uint8_t key, bool pressed) {
    switch (key) {
    case AREOS_KEY_UP:        add(KEY_UPARROW, pressed); return;
    case AREOS_KEY_DOWN:      add(KEY_DOWNARROW, pressed); return;
    case AREOS_KEY_LEFT:      add(KEY_LEFTARROW, pressed); return;
    case AREOS_KEY_RIGHT:     add(KEY_RIGHTARROW, pressed); return;
    case AREOS_KEY_CTRL:      add(KEY_FIRE, pressed); return;
    case AREOS_KEY_SHIFT:     add(KEY_RSHIFT, pressed); return;
    case AREOS_KEY_ALT:       add(KEY_RALT, pressed); return;
    case AREOS_KEY_ENTER:     add(KEY_ENTER, pressed); return;
    case AREOS_KEY_BACKSPACE: add(KEY_BACKSPACE, pressed); return;
    case AREOS_KEY_ESCAPE:    add(KEY_ESCAPE, pressed); return;
    case AREOS_KEY_TAB:       add(KEY_TAB, pressed); return;
    case ' ':
        add(KEY_USE, pressed);
        add(' ', pressed);      // for typing a saved game's name
        return;
    }
    if (key >= AREOS_KEY_F1 && key < AREOS_KEY_F1 + 10) {
        add((unsigned char)(KEY_F1 + (key - AREOS_KEY_F1)), pressed);
        return;
    }
    if (key < 32 || key > 126) return;
    // W A S D move, as in newer games, while still counting as letters (for
    // cheats and names). Not in menus, where letters jump to things.
    if (!menuactive || !pressed) {
        if (key == 'w') add(KEY_UPARROW, pressed);
        if (key == 's') add(KEY_DOWNARROW, pressed);
        if (key == 'a') add(KEY_STRAFE_L, pressed);
        if (key == 'd') add(KEY_STRAFE_R, pressed);
        if (key == 'e') add(KEY_USE, pressed);
    }
    add(key, pressed);
}

int DG_GetKey(int *pressed, unsigned char *key) {
    if (queue_from == queue_to) {
        struct areos_key_event event;
        while (areos_key_event(&event)) add_key(event.key, event.pressed);
        struct areos_mouse_event mouse;
        while (areos_mouse_event(&mouse)) add(KEY_FIRE, (mouse.buttons & AREOS_MOUSE_LEFT) != 0);
    }
    if (queue_from == queue_to) return 0;
    *pressed = queue[queue_from % QUEUE].pressed;
    *key = queue[queue_from % QUEUE].key;
    queue_from++;
    return 1;
}

// ---- Saying what's happening ----
// Doom shows its menus as pictures. These put them into words, for the
// screen reader and the terminal.

void areos_doom_say(const char *text) {
    areos_print(text);
    areos_print("\n");
}

void areos_doom_menu_item(const char *picture, int row) {
    static const struct { const char *picture, *words; } items[] = {
        { "M_NGAME", "New game" }, { "M_OPTION", "Options" }, { "M_LOADG", "Load game" },
        { "M_SAVEG", "Save game" }, { "M_RDTHIS", "Read this" }, { "M_QUITG", "Quit game" },
        { "M_EPI1", "Episode 1" }, { "M_EPI2", "Episode 2" }, { "M_EPI3", "Episode 3" }, { "M_EPI4", "Episode 4" },
        { "M_JKILL", "Easiest" }, { "M_ROUGH", "Easy" },
        { "M_HURT", "Normal" }, { "M_ULTRA", "Hard" },
        { "M_NMARE", "Nightmare: the hardest, and monsters come back" },
        { "M_ENDGAM", "End game" }, { "M_MESSG", "Messages on or off" }, { "M_DETAIL", "Graphic detail" },
        { "M_SCRNSZ", "Screen size" }, { "M_MSENS", "Mouse sensitivity" }, { "M_SVOL", "Sound volume" },
        { "M_SFXVOL", "Sound effects volume" }, { "M_MUSVOL", "Music volume" },
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (strcmp(items[i].picture, picture) == 0) { areos_doom_say(items[i].words); return; }
    }
    char text[32];
    snprintf(text, sizeof(text), "Slot %d", row + 1);
    areos_doom_say(text);
}

// ---- Starting ----

static bool file_exists(const char *path) {
    int handle = areos_file_open(path, AREOS_FILE_READ);
    if (handle < 0) return false;
    areos_file_close(handle);
    return true;
}

int main(void) {
    static char chosen[512];
    areos_get_argument(chosen, sizeof(chosen));
    areos_folder_make("/Games");
    areos_folder_make(SAVES);

    const char *wad = chosen;
    if (chosen[0] == '\0' || !file_exists(chosen)) {
        static const char *const places[] = {
            SAVES "/doom.wad", SAVES "/doom2.wad", SAVES "/doom1.wad", "disc:/freedoom1.wad",
        };
        wad = NULL;
        for (int i = 0; i < 4 && wad == NULL; i++) if (file_exists(places[i])) wad = places[i];
    }
    if (wad == NULL) {
        areos_print("Doom needs a game file. Put doom1.wad, doom.wad or doom2.wad in /Games/Doom.\n");
        return 1;
    }
    areos_doom_say("Doom. It can run Doom! Loading. Press Escape for the menu. Arrow keys or W A S D move, "
                   "Control or the left mouse button shoots, Space or E opens doors, Shift runs, 1 to 7 pick a weapon.");
    static char *arguments[] = { "doom", "-iwad", NULL, "-nogui", NULL };
    arguments[2] = (char *)wad;
    doomgeneric_Create(4, arguments);
    for (;;) doomgeneric_Tick();
}
