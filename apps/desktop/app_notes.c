// app_notes.c - the Notes window: a simple place to type.
//
// Typing is echoed to the terminal so you can hear it. "Read it all"
// reads the whole note back line by line. Clearing asks you to press
// Clear twice, so a note isn't wiped by accident.
//
// Arrow keys move through the text (and read it out), Home and End go to the
// ends of a line, with Ctrl to the ends of the note. Click to put the cursor
// somewhere. Ctrl+S saves, and saved notes show up in Files.

#include "desktop.h"
#include "ramfs.h"

#define NOTE_MAX 100000
#define AREA_X 16
#define AREA_Y 44
#define AREA_W (content_w - 32)
#define AREA_H (content_h - 44 - 18 - BTN_ROW * button_rows())

#define BTN_ROW 46
static int button_rows(void);

static char note[NOTE_MAX + 1];
static int length = 0;
static int cursor = 0;               // typing goes in front of this letter
static bool looking_around = false;  // scrolled away with the wheel: don't jump back to the cursor yet
static int top_row = 0;              // the first line shown
static int wanted_column = -1;       // moving up and down keeps to this column
static bool clear_armed = false;     // Clear was pressed once; press again to really clear
static char summary[48];             // "3 lines, 52 characters", for screen readers

enum { TEXT_AREA, SAVE, SAVE_AS, NEW_NOTE, READ_ALL, CLEAR };

static int file_id = -1;             // the file this note came from or was saved to (-1: none yet)
static uint32_t file_uid = 0;
static bool unsaved = false;           // typed since the last save
static bool new_armed = false;       // New was pressed once while there were unsaved changes
static bool naming = false;          // typing a file name for Save as
static char name_in[RAMFS_NAME_MAX];
static int name_length = 0;
static bool name_fresh = false;      // the suggested name is untouched: the first key replaces it
static char header[RAMFS_NAME_MAX + 40];
static char field_label[40];

static bool has_file(void) { return file_id >= 0 && ramfs_valid(file_id) && ramfs_uid(file_id) == file_uid; }

bool notes_unsaved(void) { return unsaved && length > 0; }

static const int widths[6] = { 0, 90, 110, 80, 150, 190 };

static int button_rows(void) {
    int x = AREA_X, rows = 1;
    for (int i = 1; i < 6; i++) {
        if (x + widths[i] > content_w - 16 && x > AREA_X) { x = AREA_X; rows++; }
        x += widths[i] + 10;
    }
    return rows;
}

static int line_count(void) {
    int lines = 1;
    for (int i = 0; i < length; i++) if (note[i] == '\n') lines++;
    return lines;
}

static void update_summary(void) {
    summary[0] = '\0';
    if (length == 0) {
        text_copy(summary, "empty", sizeof(summary));
        return;
    }
    text_append_number(summary, line_count(), sizeof(summary));
    text_append(summary, line_count() == 1 ? " line, " : " lines, ", sizeof(summary));
    text_append_number(summary, length, sizeof(summary));
    text_append(summary, " characters", sizeof(summary));
}

static int build(struct gui_item *items, int max) {
    (void)max;
    update_summary();
    if (naming) {
        text_copy(field_label, "File name", sizeof(field_label));
        items[0] = (struct gui_item){ .name = field_label, .role = GUI_ROLE_TEXT_FIELD,
            .action = ACTION(A_CONTENT, TEXT_AREA), .value = name_in,
            .x = AREA_X, .y = AREA_Y, .w = AREA_W, .h = AREA_H };
    } else {
        text_copy(field_label, "Note", sizeof(field_label));
        items[0] = (struct gui_item){ .name = field_label, .role = GUI_ROLE_TEXT_FIELD,
            .action = ACTION(A_CONTENT, TEXT_AREA), .state = summary, .value = NULL,
            .x = AREA_X, .y = AREA_Y, .w = AREA_W, .h = AREA_H };
    }
    static const char *const names[6] = { "", "Save", "Save as", "New", "Read it all", "Clear" };
    int x = AREA_X, y = content_h - BTN_ROW * button_rows() - 6;
    for (int i = 1; i < 6; i++) {
        if (x + widths[i] > content_w - 16 && x > AREA_X) { x = AREA_X; y += BTN_ROW; }
        const char *name = names[i];
        if (i == NEW_NOTE && new_armed) name = "New (press again)";
        if (i == CLEAR && clear_armed) name = "Clear (press again)";
        int w = widths[i];
        if ((i == NEW_NOTE && new_armed) ) w = 170;
        items[i] = (struct gui_item){ .name = name, .role = GUI_ROLE_BUTTON, .action = ACTION(A_CONTENT, i),
            .x = x, .y = y, .w = w, .h = 38 };
        x += w + 10;
    }
    return 6;
}

// ---- Lines ----
// The note is broken into screen lines: at new lines, and between words when a
// line gets too wide.

static int starts[NOTE_MAX + 2], ends[NOTE_MAX + 2];
static int rows = 1;

static int visible_lines(void) {
    int n = (AREA_H - 20) / 18;
    return n < 1 ? 1 : n;
}

static void lay_out(void) {
    int columns = (AREA_W - 28) / 8;
    if (columns > 250) columns = 250;
    if (columns < 10) columns = 10;
    int start = 0, space = -1;
    rows = 0;
    for (int i = 0; i <= length; i++) {
        if (i == length || note[i] == '\n') {
            starts[rows] = start; ends[rows] = i; rows++;
            start = i + 1; space = -1;
        } else if (i - start >= columns) {
            int at = space > start ? space + 1 : i;     // after the last space, if there was one
            starts[rows] = start; ends[rows] = at; rows++;
            start = at; space = -1;
        }
        if (i < length && note[i] == ' ') space = i;
    }
}

static int row_of(int place) {
    int low = 0, high = rows - 1;
    while (low < high) {        // the last line starting at or before `place`
        int middle = (low + high + 1) / 2;
        if (starts[middle] <= place) low = middle; else high = middle - 1;
    }
    return low;
}

static void say_row(int row) {
    char text[260];
    int n = ends[row] - starts[row];
    if (n > 255) n = 255;
    bool blank = true;
    for (int k = 0; k < n; k++) { text[k] = note[starts[row] + k]; if (text[k] != ' ') blank = false; }
    text[n] = '\0';
    gui_announce(blank ? "blank" : text);
}

static void say_letter(void) {
    if (cursor >= length) gui_announce("End of the note.");
    else if (note[cursor] == '\n') gui_announce("End of the line.");
    else gui_echo_char(note[cursor]);
}

static void insert(char c) {
    if (length >= NOTE_MAX) { gui_announce("This note is full."); return; }
    for (int i = length; i > cursor; i--) note[i] = note[i - 1];
    note[cursor++] = c;
    note[++length] = '\0';
    unsaved = true;
    wanted_column = -1;
    clear_armed = new_armed = false;
}

static void remove_at(int place) {
    for (int i = place; i < length; i++) note[i] = note[i + 1];
    length--;
    unsaved = true;
    wanted_column = -1;
}

static void go_to_row(int row, bool say) {
    int here = row_of(cursor);
    if (wanted_column < 0) wanted_column = cursor - starts[here];
    if (row < 0) row = 0;
    if (row >= rows) row = rows - 1;
    int last = ends[row];
    // A line that was wrapped doesn't own the place just past its end.
    if (last > starts[row] && last < length && note[last] != '\n') last--;
    cursor = starts[row] + wanted_column;
    if (cursor > last) cursor = last;
    if (say) say_row(row);
}

static bool word_letter(char c) { return c != ' ' && c != '\n'; }

static void say_word(void) {
    char text[80];
    int n = 0;
    for (int i = cursor; i < length && word_letter(note[i]) && n < 79; i++) text[n++] = note[i];
    text[n] = '\0';
    gui_announce(n == 0 ? (cursor >= length ? "End of the note." : "blank") : text);
}

// Arrow keys and friends. True if it was one of them.
static bool move_cursor(uint8_t key) {
    lay_out();
    int here = row_of(cursor);
    switch (key) {
    case AREOS_KEY_LEFT: case AREOS_KEY_RIGHT: {
        int step = key == AREOS_KEY_LEFT ? -1 : 1;
        if (ctrl_held && step > 0) {
            while (cursor < length && word_letter(note[cursor])) cursor++;
            while (cursor < length && !word_letter(note[cursor])) cursor++;
        } else if (ctrl_held) {
            while (cursor > 0 && !word_letter(note[cursor - 1])) cursor--;
            while (cursor > 0 && word_letter(note[cursor - 1])) cursor--;
        } else if (cursor + step >= 0 && cursor + step <= length) {
            cursor += step;
        }
        wanted_column = -1;
        if (ctrl_held) say_word(); else say_letter();
        return true;
    }
    case AREOS_KEY_UP:        go_to_row(here - 1, true); return true;
    case AREOS_KEY_DOWN:      go_to_row(here + 1, true); return true;
    case AREOS_KEY_PAGE_UP:   go_to_row(here - visible_lines(), true); return true;
    case AREOS_KEY_PAGE_DOWN: go_to_row(here + visible_lines(), true); return true;
    case AREOS_KEY_HOME:
        cursor = ctrl_held ? 0 : starts[here];
        wanted_column = -1;
        if (ctrl_held) say_row(0); else say_letter();
        return true;
    case AREOS_KEY_END:
        if (ctrl_held) cursor = length;
        else cursor = ends[here] > starts[here] && ends[here] < length && note[ends[here]] != '\n' ? ends[here] - 1 : ends[here];
        wanted_column = -1;
        if (ctrl_held) say_row(rows - 1); else say_letter();
        return true;
    }
    return false;
}

static void draw(struct gui_canvas *c, struct gui_item *items, int count, int focus) {
    if (naming) {
        text_copy(header, "Save as: ", sizeof(header));
        text_append(header, name_in, sizeof(header));
    } else {
        text_copy(header, has_file() ? ramfs_name(file_id) : "Untitled note", sizeof(header));
        text_append(header, unsaved ? "  (not saved)" : (has_file() ? "  (saved)" : ""), sizeof(header));
    }
    gui_text_bold(c, AREA_X, 14, header, naming ? theme->accent : theme->text, 1);
    if (naming) {
        int cx = AREA_X + gui_text_bold_width(header, 1);
        gui_fill(c, cx + 2, 12, 2, 16, theme->accent);
    }
    draw_card(c, AREA_X, AREA_Y, AREA_W, AREA_H);
    if (focus == TEXT_AREA && !naming) draw_focus_ring(c, AREA_X, AREA_Y, AREA_W, AREA_H, 9);

    lay_out();
    int visible = visible_lines();
    int here = row_of(cursor);
    if (!looking_around && here < top_row) top_row = here;
    if (!looking_around && here >= top_row + visible) top_row = here - visible + 1;
    if (top_row > rows - visible) top_row = rows - visible;
    if (top_row < 0) top_row = 0;
    int cursor_x = AREA_X + 12 + (cursor - starts[here]) * 8;
    int cursor_y = AREA_Y + 10 + (here - top_row) * 18;
    for (int r = top_row; r < rows && r < top_row + visible; r++) {
        char text[256];
        int n = ends[r] - starts[r];
        if (n > 255) n = 255;
        for (int k = 0; k < n; k++) text[k] = note[starts[r] + k];
        text[n] = '\0';
        text_mono(c, AREA_X + 12, AREA_Y + 10 + (r - top_row) * 18, text, theme->text, 1, false);
    }
    if (rows > visible) {   // a thin scroll marker on the right
        int track = AREA_H - 12, bar = track * visible / rows;
        if (bar < 12) bar = 12;
        gui_fill(c, AREA_X + AREA_W - 6, AREA_Y + 6 + (track - bar) * top_row / (rows - visible > 0 ? rows - visible : 1), 3, bar, theme->text_dim);
    }
    if (length == 0 && focus != TEXT_AREA) {
        gui_text(c, AREA_X + 12, AREA_Y + 10, "Type something...", theme->text_dim, 1);
    }
    if (focus == TEXT_AREA && !naming && here >= top_row && here < top_row + visible && now_ms % 1060 < 600) {
        gui_fill(c, cursor_x + 1, cursor_y, 2, 16, theme->accent);
    }

    (void)count;
    for (int i = 1; i < 6; i++) {
        draw_window_item(c, &items[i], i == focus, i == hovered_window_item);
    }
}

// ---- Saving and opening ----

static int save_dir(void) {
    int d = files_current_dir();
    if (d == ramfs_root()) {
        int docs = ramfs_find(d, "Documents");
        if (docs >= 0 && ramfs_is_dir(docs)) return docs;
    }
    return d;
}

static void toast_saved(const char *name) {
    char t[RAMFS_NAME_MAX + 20];
    text_copy(t, "Saved ", sizeof(t));
    text_append(t, name, sizeof(t));
    toast_show(t);
}

static void begin_save_as(void) {
    naming = true;
    windows[WIN_NOTES].focus = TEXT_AREA;
    if (has_file()) text_copy(name_in, ramfs_name(file_id), sizeof(name_in));
    else ramfs_unique_name(save_dir(), "Note", ".txt", name_in, sizeof(name_in));
    name_length = text_length(name_in);
    name_fresh = true;
    gui_line_start();
    gui_line_add("Save as. Type a file name, then press Enter. Escape cancels. It says ");
    gui_line_add(name_in);
    gui_line_add(".");
    gui_line_say();
}

static void finish_save_as(void) {
    char name[RAMFS_NAME_MAX];
    text_copy(name, name_in, sizeof(name));
    bool dot = false;
    for (int i = 0; name[i]; i++) if (name[i] == '.') dot = true;
    if (!dot && text_length(name) + 4 < RAMFS_NAME_MAX) text_append(name, ".txt", sizeof(name));
    if (!ramfs_name_ok(name)) { gui_announce(ramfs_error_words(RAMFS_BAD_NAME)); return; }
    int dir = has_file() ? ramfs_parent(file_id) : save_dir();
    int existing = ramfs_find(dir, name);
    if (existing >= 0 && !(has_file() && existing == file_id)) {
        gui_announce(ramfs_is_dir(existing) ? "A folder has that name. Type another name." : "A file with that name already exists. Type another name.");
        return;
    }
    int id = existing;
    bool made = false;
    if (id < 0) {
        id = ramfs_create(dir, name, false);
        if (id < 0) { gui_announce(ramfs_error_words(id)); return; }
        made = true;
    }
    int result = ramfs_write(id, note, length);
    if (result != RAMFS_OK) {
        if (made) ramfs_remove(id);
        gui_announce(ramfs_error_words(result));
        return;
    }
    file_id = id; file_uid = ramfs_uid(id);
    unsaved = false; naming = false;
    char path[RAMFS_PATH_MAX];
    ramfs_path(id, path, sizeof(path));
    gui_line_start(); gui_line_add("Saved as "); gui_line_add(path); gui_line_add("."); gui_line_say();
    toast_saved(name);
}

static void save_now(void) {
    if (naming) { finish_save_as(); return; }
    if (!has_file()) { begin_save_as(); return; }
    int result = ramfs_write(file_id, note, length);
    if (result != RAMFS_OK) { gui_announce(ramfs_error_words(result)); return; }
    unsaved = false;
    gui_line_start(); gui_line_add("Saved "); gui_line_add(ramfs_name(file_id)); gui_line_add("."); gui_line_say();
    toast_saved(ramfs_name(file_id));
}

void notes_open_file(int id) {
    if (!ramfs_valid(id) || ramfs_is_dir(id)) return;
    if (has_file() && file_id == id) { open_window(WIN_NOTES); gui_announce("That file is already open in Notes."); return; }
    if (unsaved) {
        open_window(WIN_NOTES);
        gui_announce("Notes has changes that aren't saved. Save or clear them first, then open the file again.");
        return;
    }
    const char *data = ramfs_data(id);
    int size = (int)ramfs_size(id);
    length = 0;
    cursor = 0; top_row = 0; wanted_column = -1;
    bool cut = ramfs_size(id) > RAMFS_MAX_FILE, odd = false;
    for (int i = 0; i < size; i++) {
        char ch = data[i];
        if (ch == '\r') continue;
        if (ch == '\t') ch = ' ';
        if (ch != '\n' && (ch < 32 || ch > 126)) { ch = '?'; odd = true; }
        if (length >= NOTE_MAX) { cut = true; break; }
        note[length++] = ch;
    }
    note[length] = '\0';
    bool only_copy = cut || odd;   // saving this over the original would lose something
    clear_armed = new_armed = naming = false;
    unsaved = false;
    file_id = only_copy ? -1 : id;
    file_uid = only_copy ? 0 : ramfs_uid(id);
    open_window(WIN_NOTES);
    windows[WIN_NOTES].focus = TEXT_AREA;
    gui_line_start();
    gui_line_add("Opened "); gui_line_add(ramfs_name(id)); gui_line_add(". ");
    update_summary();
    gui_line_add(summary); gui_line_add(".");
    if (cut) gui_line_add(" It was too long, so only the first part is here. Save as a new name to keep it.");
    else if (odd) gui_line_add(" It has letters Notes can't show yet, so this is a copy. Saving asks for a new name, and your original stays safe.");
    gui_line_say();
    if (only_copy) unsaved = true;
}

// A file or folder is about to be deleted in Files.
void notes_file_deleted(int id) {
    if (file_id >= 0 && ramfs_valid(file_id) && ramfs_is_inside(file_id, id)) {
        file_id = -1;
        if (length > 0) unsaved = true;
    }
}

static void wheel(int lines) {
    looking_around = true;
    top_row += lines;       // draw() keeps it in range
}

static int menu(struct menu_entry *list, int x, int y) {
    (void)x; (void)y;
    if (naming) return 0;
    list[0] = (struct menu_entry){ "Save", ACTION(A_CONTENT, SAVE), false };
    list[1] = (struct menu_entry){ "Save as", ACTION(A_CONTENT, SAVE_AS), false };
    list[2] = (struct menu_entry){ "Read it all", ACTION(A_CONTENT, READ_ALL), false };
    list[3] = (struct menu_entry){ "New note", ACTION(A_CONTENT, NEW_NOTE), false };
    return 4;
}

static bool key(struct areos_key_event *e, struct gui_item *items, int count, int *focus) {
    (void)items; (void)count;
    looking_around = false;
    if (ctrl_held && e->key == 's') { save_now(); return true; }
    if (*focus != TEXT_AREA) {
        return false;
    }
    if (naming) {
        if (e->key == AREOS_KEY_ESCAPE) { naming = false; gui_announce("Cancelled."); return true; }
        if (e->key == AREOS_KEY_ENTER) { finish_save_as(); return true; }
        if (e->key == AREOS_KEY_BACKSPACE) {
            if (name_fresh) { name_in[0] = '\0'; name_length = 0; name_fresh = false; gui_announce("Name cleared."); return true; }
            if (name_length > 0) { name_in[--name_length] = '\0'; gui_echo_backspace(); }
            return true;
        }
        char ch = e->character;
        if (ch >= 32 && ch <= 126 && ch != '/' && ch != '\\') {
            if (name_fresh) { name_in[0] = '\0'; name_length = 0; name_fresh = false; }
            if (name_length < RAMFS_NAME_MAX - 1) { name_in[name_length++] = ch; name_in[name_length] = '\0'; gui_echo_char(ch); }
            return true;
        }
        return false;
    }
    if (e->key == AREOS_KEY_BACKSPACE) {
        if (cursor > 0) {
            bool was_newline = note[cursor - 1] == '\n';
            remove_at(--cursor);
            if (was_newline) gui_announce("Joined lines.");
            else gui_echo_backspace();
            request_redraw();
        }
        return true;
    }
    if (e->key == AREOS_KEY_DELETE) {
        if (cursor < length) {
            remove_at(cursor);
            say_letter();
            request_redraw();
        }
        return true;
    }
    if (e->key == AREOS_KEY_ENTER) {
        insert('\n');
        gui_announce("New line.");
        request_redraw();
        return true;
    }
    if (move_cursor(e->key)) { request_redraw(); return true; }
    char c = e->character;
    if (c >= 32 && c <= 126 && !ctrl_held && !alt_held) {
        insert(c);
        gui_echo_char(c);
        request_redraw();
        return true;
    }
    return false;  // Tab, Escape... handled as usual
}

static void read_all(void) {
    if (length == 0) {
        gui_announce("The note is empty.");
        return;
    }
    int line = 1, start = 0;
    for (int i = 0; i <= length; i++) {
        if (i == length || note[i] == '\n') {
            char text[160];
            text_copy(text, "Line ", sizeof(text));
            text_append_number(text, line, sizeof(text));
            text_append(text, ": ", sizeof(text));
            int used = text_length(text);
            int n = i - start;
            if (used + n > 159) n = 159 - used;
            for (int k = 0; k < n; k++) text[used + k] = note[start + k];
            text[used + n] = '\0';
            if (n == 0) text_append(text, "blank", sizeof(text));
            gui_announce(text);
            line++;
            start = i + 1;
        }
    }
}

static void choose(int index) {
    if (index == TEXT_AREA) {
        if (click_y >= AREA_Y && !naming) {   // a click: put the cursor there
            lay_out();
            int row = top_row + (click_y - AREA_Y - 10) / 18;
            wanted_column = (click_x - AREA_X - 12 + 4) / 8;
            if (wanted_column < 0) wanted_column = 0;
            go_to_row(row, true);
            wanted_column = -1;
            request_redraw();
        }
        return;
    }
    if (naming && index != SAVE && index != SAVE_AS) naming = false;
    if (index != CLEAR) clear_armed = false;
    if (index != NEW_NOTE) new_armed = false;
    if (index == SAVE) {
        save_now();
    } else if (index == SAVE_AS) {
        if (naming) finish_save_as(); else begin_save_as();
    } else if (index == NEW_NOTE) {
        if (length == 0 && !has_file()) {
            gui_announce("This is already a new, empty note.");
        } else if (unsaved && !new_armed) {
            new_armed = true;
            gui_announce("This note has changes that aren't saved. Press New again to start over without saving.");
        } else {
            length = cursor = top_row = 0; note[0] = '\0';
            file_id = -1; unsaved = false; new_armed = false;
            windows[WIN_NOTES].focus = TEXT_AREA;
            gui_announce("New note.");
        }
    } else if (index == READ_ALL) {
        read_all();
    } else if (index == CLEAR) {
        if (length == 0) {
            gui_announce("The note is already empty.");
        } else if (!clear_armed) {
            clear_armed = true;
            gui_announce("Press Clear again to erase the whole note.");
        } else {
            length = cursor = top_row = 0;
            note[0] = '\0';
            clear_armed = false;
            unsaved = true;
            gui_announce("Note cleared.");
        }
    }
    request_redraw();
}

static void opened(void) {
    gui_announce("Type to write. Arrow keys move through the text. Control S saves. Tab moves to the buttons.");
}

const struct window_app app_notes = {
    .title = "Notes", .icon = ICON_NOTES, .width = 700, .height = 440, .resizable = true,
    .build = build, .draw = draw, .key = key, .choose = choose, .opened = opened, .scroll = wheel, .menu = menu,
};
