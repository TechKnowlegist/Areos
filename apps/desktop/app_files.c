// app_files.c - the Files window: look around your files, make folders and
// documents, copy, move, rename and delete them, and open them.
//
// What opening does depends on the kind of file: programs (.arx) run, Doom
// games (.wad) open in Doom, pictures open in Paint, and text opens in Notes.
//
// Keyboard: Up and Down choose, Enter opens, Backspace goes up a folder,
// F4 renames, Delete deletes (press it twice), Ctrl+C copies, Ctrl+X cuts,
// Ctrl+V pastes, and typing a letter jumps to
// the next name that starts with it. Tab moves to the buttons.

#include "desktop.h"
#include "ramfs.h"

#define LIST_X 16
#define LIST_Y 44
#define ROW_H 26
#define BTN_H 38
#define BTN_ROW 46

enum { LIST, B_UP, B_OPEN, B_NEW_FOLDER, B_NEW_DOC, B_RENAME, B_DELETE, B_COPY, B_CUT, B_PASTE, B_OK, B_CANCEL };
enum { M_BROWSE, M_NEW_FOLDER, M_NEW_DOC, M_RENAME };

static int cur = 0;                  // the folder being shown
static int ids[RAMFS_MAX_NODES];     // what is in it
static int count = 0;
static int sel = 0, scroll = 0;
static int mode = M_BROWSE;
static char input[RAMFS_NAME_MAX];
static int input_length = 0;
static bool input_fresh = false;     // the suggested name is still untouched: the first key replaces it
static int rename_uid = 0, rename_id = -1;
static bool delete_armed = false;
static char list_state[300];
static char field_name[160];
static char path_text[RAMFS_PATH_MAX];
static int held_id = -1;             // what Copy or Cut picked up
static uint32_t held_uid = 0;
static bool held_cut = false;

int files_current_dir(void) {
    if (!ramfs_is_dir(cur)) cur = ramfs_root();
    return cur;
}

static void refresh(void) {
    if (!ramfs_is_dir(cur)) cur = ramfs_root();
    count = ramfs_list(cur, ids, RAMFS_MAX_NODES);
    if (sel >= count) sel = count - 1;
    if (sel < 0) sel = 0;
}

static bool ends_with(const char *name, const char *ending) {
    int n = text_length(name), e = text_length(ending);
    if (n <= e) return false;
    for (int i = 0; i < e; i++) if (to_lower(name[n - e + i]) != ending[i]) return false;
    return true;
}

enum file_kind { KIND_FOLDER, KIND_APP, KIND_DOOM, KIND_TEXT, KIND_PICTURE, KIND_OTHER };

static enum file_kind kind_of(int id) {
    static const char *const text_endings[] = {
        ".txt", ".md", ".csv", ".ini", ".cfg", ".log", ".json", ".html", ".htm", ".css", ".js", ".c", ".h", ".py", ".xml",
    };
    if (ramfs_is_dir(id)) return KIND_FOLDER;
    const char *name = ramfs_name(id);
    if (ends_with(name, ".arx")) return KIND_APP;
    if (ends_with(name, ".wad")) return KIND_DOOM;
    if (ends_with(name, ".png") || ends_with(name, ".jpg") || ends_with(name, ".jpeg") || ends_with(name, ".bmp") || ends_with(name, ".gif")) return KIND_PICTURE;
    for (unsigned i = 0; i < sizeof(text_endings) / sizeof(text_endings[0]); i++) if (ends_with(name, text_endings[i])) return KIND_TEXT;
    return KIND_OTHER;
}

static const char *kind_words(int id) {
    switch (kind_of(id)) {
    case KIND_FOLDER: return "folder";
    case KIND_APP:    return "app";
    case KIND_DOOM:   return "Doom game";
    case KIND_TEXT:   return "document";
    case KIND_PICTURE: return "picture";
    default:          return "file";
    }
}

// "12 bytes", "3.4 KB", "28 MB"
static void append_size(char *out, int64_t bytes, int max) {
    if (bytes < 1000) {
        text_append_number(out, bytes, max);
        text_append(out, bytes == 1 ? " byte" : " bytes", max);
        return;
    }
    static const char *const units[] = { " KB", " MB", " GB", " TB" };
    int unit = 0;
    int64_t tenths = bytes * 10 / 1024;
    while (tenths >= 10000 && unit < 3) { tenths /= 1024; unit++; }
    text_append_number(out, tenths / 10, max);
    if (tenths < 1000 && tenths % 10 != 0) { text_append(out, ".", max); text_append_number(out, tenths % 10, max); }
    text_append(out, units[unit], max);
}

static void append_date(char *out, int id, int max) {
    static const char *const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    struct ramfs_date d = ramfs_date(id);
    if (d.month < 1 || d.month > 12) return;
    text_append(out, months[d.month - 1], max);
    text_append(out, " ", max);
    text_append_number(out, d.day, max);
    text_append(out, ", ", max);
    text_append_number(out, d.year, max);
}

static void describe(int id, char *out, int max) {
    text_copy(out, ramfs_name(id), max);
    text_append(out, ", ", max);
    text_append(out, kind_words(id), max);
    text_append(out, ", ", max);
    if (ramfs_is_dir(id)) {
        int64_t n = ramfs_size(id);
        if (n == 0) text_append(out, "empty", max);
        else { text_append_number(out, n, max); text_append(out, n == 1 ? " item" : " items", max); }
    } else {
        append_size(out, ramfs_size(id), max);
        text_append(out, ", changed ", max);
        append_date(out, id, max);
    }
    if (held_cut && id == held_id && ramfs_uid(id) == held_uid) text_append(out, ", cut", max);
}

static void say_selection(void) {
    char text[320];
    if (count == 0) { gui_announce("This folder is empty."); return; }
    describe(ids[sel], text, sizeof(text));
    text_append(text, ". ", sizeof(text));
    text_append_number(text, sel + 1, sizeof(text));
    text_append(text, " of ", sizeof(text));
    text_append_number(text, count, sizeof(text));
    text_append(text, ".", sizeof(text));
    gui_announce(text);
}

static void say_folder(void) {
    char text[320];
    text_copy(text, cur == ramfs_root() ? "Files" : ramfs_name(cur), sizeof(text));
    text_append(text, ", folder. ", sizeof(text));
    if (count == 0) text_append(text, "Empty.", sizeof(text));
    else { text_append_number(text, count, sizeof(text)); text_append(text, count == 1 ? " item." : " items.", sizeof(text)); }
    gui_announce(text);
}

// ---- Layout ----

#define BROWSE_BUTTONS 9
static const int browse_widths[BROWSE_BUTTONS] = { 76, 64, 112, 132, 66, 58, 70, 80, 112 };
static const int naming_widths[2] = { 130, 110 };

static int button_rows(void) {
    const int *w = mode == M_BROWSE ? browse_widths : naming_widths;
    int n = mode == M_BROWSE ? BROWSE_BUTTONS : 2;
    int x = LIST_X, rows = 1;
    for (int i = 0; i < n; i++) {
        if (x + w[i] > content_w - 16 && x > LIST_X) { x = LIST_X; rows++; }
        x += w[i] + 10;
    }
    return rows;
}

static int list_h(void) {
    int h = content_h - LIST_Y - button_rows() * BTN_ROW - 10;
    return h < ROW_H * 2 + 8 ? ROW_H * 2 + 8 : h;
}

static int visible_rows(void) { return (list_h() - 8) / ROW_H; }

static void keep_visible(void) {
    int rows = visible_rows();
    if (rows < 1) rows = 1;
    if (sel < scroll) scroll = sel;
    if (sel >= scroll + rows) scroll = sel - rows + 1;
    if (scroll < 0) scroll = 0;
}

// Is there something to paste?
static bool holding(void) { return held_id >= 0 && ramfs_valid(held_id) && ramfs_uid(held_id) == held_uid; }

static int build(struct gui_item *items, int max) {
    (void)max;
    refresh();
    int most = count - visible_rows();
    if (scroll > most) scroll = most;
    if (scroll < 0) scroll = 0;
    int n = 0;
    int list_w = content_w - 32;
    // path for the screen reader
    ramfs_path(cur, path_text, sizeof(path_text));
    if (mode == M_BROWSE) {
        list_state[0] = '\0';
        if (count == 0) text_copy(list_state, "empty", sizeof(list_state));
        else describe(ids[sel], list_state, sizeof(list_state));
        if (count > 0) {
            text_append(list_state, ". ", sizeof(list_state));
            text_append_number(list_state, sel + 1, sizeof(list_state));
            text_append(list_state, " of ", sizeof(list_state));
            text_append_number(list_state, count, sizeof(list_state));
        }
        field_name[0] = '\0';
        text_copy(field_name, "Files in ", sizeof(field_name));
        text_append(field_name, cur == ramfs_root() ? "the top folder" : ramfs_name(cur), sizeof(field_name));
        items[n++] = (struct gui_item){ .name = field_name, .role = GUI_ROLE_LIST, .action = ACTION(A_CONTENT, LIST),
            .state = list_state, .x = LIST_X, .y = LIST_Y, .w = list_w, .h = list_h() };
    } else {
        text_copy(field_name, mode == M_RENAME ? "New name" : (mode == M_NEW_FOLDER ? "Name for the new folder" : "Name for the new document"), sizeof(field_name));
        items[n++] = (struct gui_item){ .name = field_name, .role = GUI_ROLE_TEXT_FIELD, .action = ACTION(A_CONTENT, LIST),
            .value = input, .x = LIST_X, .y = 6, .w = list_w, .h = 32 };
    }
    int x = LIST_X, y = LIST_Y + list_h() + 8;
    const int *w = mode == M_BROWSE ? browse_widths : naming_widths;
    int total = mode == M_BROWSE ? BROWSE_BUTTONS : 2;
    for (int i = 0; i < total; i++) {
        if (x + w[i] > content_w - 16 && x > LIST_X) { x = LIST_X; y += BTN_ROW; }
        struct gui_item it = { .role = GUI_ROLE_BUTTON, .x = x, .y = y, .w = w[i], .h = BTN_H };
        if (mode == M_BROWSE) {
            static const char *const names[BROWSE_BUTTONS] = { "Go up", "Open", "New folder", "New document", "Copy", "Cut", "Paste", "Rename", "Delete" };
            static const int acts[BROWSE_BUTTONS] = { B_UP, B_OPEN, B_NEW_FOLDER, B_NEW_DOC, B_COPY, B_CUT, B_PASTE, B_RENAME, B_DELETE };
            it.name = names[i]; it.action = ACTION(A_CONTENT, acts[i]);
            if (i == 0 && cur == ramfs_root()) it.disabled = true;
            if ((i == 1 || i == 4 || i == 5 || i >= 7) && count == 0) it.disabled = true;
            if (i == 6 && !holding()) it.disabled = true;
            if (i == 8 && delete_armed) it.name = "Delete now?";
        } else {
            it.name = i == 0 ? (mode == M_RENAME ? "Rename" : "Create") : "Cancel";
            it.action = ACTION(A_CONTENT, i == 0 ? B_OK : B_CANCEL);
        }
        items[n++] = it;
        x += w[i] + 10;
    }
    return n;
}

// ---- Drawing ----

static void draw_folder_icon(struct gui_canvas *c, int x, int y) {
    gui_rounded(c, x, y + 2, 10, 6, 2, 0xD9A92B);
    gui_rounded(c, x, y + 5, 20, 13, 3, 0xF2C94C);
}

static void draw_doc_icon(struct gui_canvas *c, int x, int y) {
    gui_rounded(c, x + 3, y, 14, 18, 2, 0xF4F4F4);
    gui_fill(c, x + 6, y + 5, 8, 1, 0x888888);
    gui_fill(c, x + 6, y + 9, 8, 1, 0x888888);
    gui_fill(c, x + 6, y + 13, 5, 1, 0x888888);
}

static void draw_picture_icon(struct gui_canvas *c, int x, int y) {
    gui_rounded(c, x, y + 1, 20, 16, 2, 0xF4F4F4);
    gui_fill(c, x + 2, y + 3, 16, 12, 0x4FC3F7);
    gui_circle(c, x + 14, y + 6, 2, 0xFFE600);
    gui_line(c, x + 3, y + 13, x + 8, y + 8, 2, 0x0B7A2B);
    gui_line(c, x + 8, y + 8, x + 13, y + 13, 2, 0x0B7A2B);
}

static void draw_app_icon(struct gui_canvas *c, int x, int y) {
    gui_rounded(c, x + 1, y, 18, 18, 5, theme->accent);
    gui_fill(c, x + 6, y + 5, 8, 8, theme->background);
}

// Free space, asked for at most once every couple of seconds.
static int64_t free_space(void) {
    static uint64_t asked_at = 0;
    static struct areos_disk_info disk;
    if (asked_at == 0 || now_ms - asked_at > 2000) {
        areos_disk_info(&disk);
        asked_at = now_ms;
    }
    return (int64_t)disk.free;
}

static void draw(struct gui_canvas *c, struct gui_item *items, int n, int focus) {
    int list_w = content_w - 32;
    int lh = list_h();
    if (mode == M_BROWSE) {
        char head[240];
        text_copy(head, "Location: ", sizeof(head));
        text_append(head, path_text, sizeof(head));
        gui_text_bold(c, LIST_X, 14, head, theme->text, 1);
        // On the right: how much room is left.
        char room[60];
        if (ramfs_on_disk()) {
            room[0] = '\0';
            append_size(room, free_space(), sizeof(room));
            text_append(room, " free", sizeof(room));
        } else text_copy(room, "No disk: kept in memory", sizeof(room));
        gui_text(c, LIST_X + list_w - gui_text_width(room, 1), 14, room, theme->text_dim, 1);
    } else {
        gui_rounded(c, LIST_X, 6, list_w, 32, 7, theme->background);
        gui_outline(c, LIST_X, 6, list_w, 32, 7, 2, theme->accent);
        char line[96];
        text_copy(line, field_name, sizeof(line));
        text_append(line, ": ", sizeof(line));
        text_append(line, input, sizeof(line));
        gui_text(c, LIST_X + 10, 14, line, theme->text, 1);
        int cx = LIST_X + 10 + gui_text_width(line, 1);
        gui_fill(c, cx + 1, 12, 2, 16, theme->accent);
    }
    draw_card(c, LIST_X, LIST_Y, list_w, lh);
    if (mode == M_BROWSE && focus == LIST) draw_focus_ring(c, LIST_X, LIST_Y, list_w, lh, 9);
    int rows = visible_rows();
    if (count == 0) gui_text(c, LIST_X + 14, LIST_Y + 14, "This folder is empty.", theme->text_dim, 1);
    for (int r = 0; r < rows && scroll + r < count; r++) {
        int idx = scroll + r;
        int id = ids[idx];
        int y = LIST_Y + 4 + r * ROW_H;
        if (idx == sel) gui_rounded(c, LIST_X + 4, y, list_w - 8, ROW_H - 2, 6, theme->selected);
        if (ramfs_is_dir(id)) draw_folder_icon(c, LIST_X + 12, y + 3); else if (kind_of(id) == KIND_APP || kind_of(id) == KIND_DOOM) draw_app_icon(c, LIST_X + 12, y + 3);
        else if (kind_of(id) == KIND_PICTURE) draw_picture_icon(c, LIST_X + 12, y + 3);
        else draw_doc_icon(c, LIST_X + 12, y + 3);
        bool cut = held_cut && holding() && id == held_id;
        // Leave room for the date and size columns; long names end in "...".
        text_fitted(c, LIST_X + 42, y + 5, list_w - 42 - 260, ramfs_name(id), cut ? theme->text_dim : theme->text, 1);
        char detail[40];
        detail[0] = '\0';
        append_date(detail, id, sizeof(detail));
        gui_text(c, LIST_X + list_w - 250, y + 5, detail, theme->text_dim, 1);
        detail[0] = '\0';
        if (ramfs_is_dir(id)) {
            int64_t k = ramfs_size(id);
            if (k == 0) text_copy(detail, "empty", sizeof(detail));
            else { text_append_number(detail, k, sizeof(detail)); text_append(detail, k == 1 ? " item" : " items", sizeof(detail)); }
        } else {
            append_size(detail, ramfs_size(id), sizeof(detail));
        }
        gui_text(c, LIST_X + list_w - 16 - gui_text_width(detail, 1), y + 5, detail, theme->text_dim, 1);
    }
    if (count > rows) {   // a thin scroll marker on the right
        int track = lh - 12;
        int bar = track * rows / count;
        if (bar < 12) bar = 12;
        int pos = (track - bar) * scroll / (count - rows);
        gui_fill(c, LIST_X + list_w - 6, LIST_Y + 6 + pos, 3, bar, theme->text_dim);
    }
    for (int i = 1; i < n; i++) draw_window_item(c, &items[i], i == focus, i == hovered_window_item);
}

// ---- Actions ----

static void go_to(int dir) {
    cur = dir;
    sel = 0; scroll = 0;
    delete_armed = false;
    refresh();
    say_folder();
}

static void go_up(void) {
    if (cur == ramfs_root()) { gui_announce("Already at the top."); return; }
    int old = cur;
    cur = ramfs_parent(cur);
    refresh();
    sel = 0;
    for (int i = 0; i < count; i++) if (ids[i] == old) sel = i;
    scroll = 0;
    delete_armed = false;
    keep_visible();
    say_folder();
}

// Does this look like text, whatever it's called?
static bool looks_like_text(int id) {
    if (ramfs_size(id) > RAMFS_MAX_FILE) return false;
    const char *data = ramfs_data(id);
    int64_t n = ramfs_size(id);
    for (int64_t i = 0; i < n && i < 1000; i++) {
        unsigned char ch = (unsigned char)data[i];
        if (ch < 32 && ch != '\n' && ch != '\r' && ch != '\t') return false;
    }
    return true;
}

static void open_selected(void) {
    if (count == 0) { gui_announce("This folder is empty."); return; }
    int id = ids[sel];
    char path[RAMFS_PATH_MAX];
    switch (kind_of(id)) {
    case KIND_FOLDER:
        go_to(id);
        break;
    case KIND_APP:
        ramfs_path(id, path, sizeof(path));
        if (!ramfs_on_disk() || !launch_file(path, "")) gui_announce("That app couldn't be opened.");
        break;
    case KIND_DOOM:
        ramfs_path(id, path, sizeof(path));
        if (!ramfs_on_disk() || !launch_file("doom.arx", path)) gui_announce("Doom couldn't be opened.");
        break;
    case KIND_PICTURE:
        paint_open_file(id);
        break;
    default:
        if (looks_like_text(id)) notes_open_file(id);
        else gui_announce("AREOS doesn't know how to open this kind of file yet.");
        break;
    }
}

// ---- Copy, cut and paste ----

static void pick_up(bool cut) {
    if (count == 0) { gui_announce("There is nothing here to pick up."); return; }
    held_id = ids[sel];
    held_uid = ramfs_uid(held_id);
    held_cut = cut;
    gui_line_start();
    gui_line_add(cut ? "Cut " : "Copied ");
    gui_line_add(ramfs_name(held_id));
    gui_line_add(". Go to a folder and press Control V to paste it.");
    gui_line_say();
}

// A name for the copy that isn't taken: "Song.txt", "Song copy.txt", "Song copy 2.txt"...
static void copy_name(int id, int dir, char *out, int max) {
    if (ramfs_find(dir, ramfs_name(id)) < 0) { text_copy(out, ramfs_name(id), max); return; }
    char base[RAMFS_NAME_MAX], ending[RAMFS_NAME_MAX] = "";
    text_copy(base, ramfs_name(id), sizeof(base));
    if (!ramfs_is_dir(id)) {
        for (int i = text_length(base) - 1; i > 0; i--) {
            if (base[i] == '.') { text_copy(ending, base + i, sizeof(ending)); base[i] = '\0'; break; }
        }
    }
    text_append(base, " copy", sizeof(base));
    ramfs_unique_name(dir, base, ending, out, max);
}

static void paste(void) {
    if (!holding()) { gui_announce("There is nothing to paste. Choose something and press Control C or Control X first."); return; }
    int result;
    char name[RAMFS_NAME_MAX];
    if (held_cut) {
        text_copy(name, ramfs_name(held_id), sizeof(name));
        result = ramfs_move(held_id, cur);
        if (result == RAMFS_OK) held_cut = false;
    } else {
        copy_name(held_id, cur, name, sizeof(name));
        result = ramfs_copy(held_id, cur, name);
        if (result > 0) result = RAMFS_OK;
    }
    refresh();
    if (result != RAMFS_OK) { gui_announce(ramfs_error_words(result)); return; }
    int made = ramfs_find(cur, name);
    for (int i = 0; i < count; i++) if (ids[i] == made) sel = i;
    keep_visible();
    gui_line_start(); gui_line_add("Pasted "); gui_line_add(name); gui_line_add("."); gui_line_say();
}

static void start_naming(int new_mode) {
    if (new_mode == M_RENAME) {
        if (count == 0) { gui_announce("There is nothing to rename."); return; }
        rename_id = ids[sel];
        rename_uid = (int)ramfs_uid(rename_id);
        text_copy(input, ramfs_name(rename_id), sizeof(input));
    } else if (new_mode == M_NEW_FOLDER) {
        ramfs_unique_name(cur, "Untitled folder", "", input, sizeof(input));
    } else {
        ramfs_unique_name(cur, "Untitled", ".txt", input, sizeof(input));
    }
    input_length = text_length(input);
    input_fresh = true;
    mode = new_mode;
    delete_armed = false;
    windows[WIN_FILES].focus = 0;
    gui_line_start();
    gui_line_add(new_mode == M_RENAME ? "Rename. Type the new name, then press Enter. Escape cancels. It says " : "Type a name, then press Enter. Escape cancels. It says ");
    gui_line_add(input);
    gui_line_add(".");
    gui_line_say();
}

static void cancel_naming(void) {
    mode = M_BROWSE;
    windows[WIN_FILES].focus = 0;
    gui_announce("Cancelled.");
}

static void finish_naming(void) {
    int result;
    if (mode == M_RENAME) {
        if (!ramfs_valid(rename_id) || (int)ramfs_uid(rename_id) != rename_uid) { mode = M_BROWSE; gui_announce("That isn't there any more."); return; }
        result = ramfs_rename(rename_id, input);
        if (result == RAMFS_OK) {
            gui_line_start(); gui_line_add("Renamed to "); gui_line_add(input); gui_line_add("."); gui_line_say();
        }
    } else {
        result = ramfs_create(cur, input, mode == M_NEW_FOLDER);
        if (result >= 0) {
            if (mode == M_NEW_DOC) ramfs_write(result, "", 0);
            gui_line_start(); gui_line_add(mode == M_NEW_FOLDER ? "Folder " : "Document ");
            gui_line_add(input); gui_line_add(" created."); gui_line_say();
            result = RAMFS_OK;
        }
    }
    if (result != RAMFS_OK) { gui_announce(ramfs_error_words(result)); return; }   // stay, so the name can be fixed
    int made = ramfs_find(cur, input);
    mode = M_BROWSE;
    refresh();
    for (int i = 0; i < count; i++) if (ids[i] == made) sel = i;
    keep_visible();
    windows[WIN_FILES].focus = 0;
}

static void delete_selected(void) {
    if (count == 0) { gui_announce("There is nothing to delete."); return; }
    int id = ids[sel];
    if (!delete_armed) {
        delete_armed = true;
        char text[200];
        text_copy(text, "Press Delete again to delete ", sizeof(text));
        text_append(text, ramfs_name(id), sizeof(text));
        if (ramfs_is_dir(id) && ramfs_size(id) > 0) text_append(text, " and everything in it", sizeof(text));
        text_append(text, ".", sizeof(text));
        gui_announce(text);
        return;
    }
    char name[RAMFS_NAME_MAX];
    text_copy(name, ramfs_name(id), sizeof(name));
    notes_file_deleted(id);
    int result = ramfs_remove(id);
    delete_armed = false;
    if (result != RAMFS_OK) { gui_announce(ramfs_error_words(result)); return; }
    refresh();
    keep_visible();
    gui_line_start(); gui_line_add("Deleted "); gui_line_add(name); gui_line_add(". ");
    if (count == 0) gui_line_add("The folder is empty.");
    else { gui_line_add(ramfs_name(ids[sel])); gui_line_add(" is selected."); }
    gui_line_say();
}

static void select_index(int index, bool say) {
    if (count == 0) return;
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    if (index != sel) delete_armed = false;
    sel = index;
    keep_visible();
    if (say) say_selection();
}

static bool key(struct areos_key_event *e, struct gui_item *items, int n, int *focus) {
    (void)items; (void)n;
    if (mode != M_BROWSE) {
        if (*focus != LIST) {
            if (e->key == AREOS_KEY_ESCAPE) { cancel_naming(); return true; }
            return false;
        }
        if (e->key == AREOS_KEY_ESCAPE) { cancel_naming(); return true; }
        if (e->key == AREOS_KEY_ENTER) { finish_naming(); return true; }
        if (e->key == AREOS_KEY_BACKSPACE) {
            if (input_fresh) { input[0] = '\0'; input_length = 0; input_fresh = false; gui_announce("Name cleared."); return true; }
            if (input_length > 0) { input[--input_length] = '\0'; gui_echo_backspace(); }
            return true;
        }
        char ch = e->character;
        if (ch >= 32 && ch <= 126 && ch != '/' && ch != '\\' && !ctrl_held) {
            if (input_fresh) { input[0] = '\0'; input_length = 0; input_fresh = false; }
            if (input_length < RAMFS_NAME_MAX - 1) { input[input_length++] = ch; input[input_length] = '\0'; gui_echo_char(ch); }
            return true;
        }
        return false;
    }
    if (ctrl_held) {
        switch (e->key) {
        case 'c': pick_up(false); return true;
        case 'x': pick_up(true); return true;
        case 'v': paste(); return true;
        }
    }
    if (*focus != LIST) return false;
    switch (e->key) {
    case AREOS_KEY_UP: select_index(sel - 1, true); return true;
    case AREOS_KEY_DOWN: select_index(sel + 1, true); return true;
    case AREOS_KEY_HOME: select_index(0, true); return true;
    case AREOS_KEY_END: select_index(count - 1, true); return true;
    case AREOS_KEY_PAGE_UP: select_index(sel - visible_rows(), true); return true;
    case AREOS_KEY_PAGE_DOWN: select_index(sel + visible_rows(), true); return true;
    case AREOS_KEY_LEFT: case AREOS_KEY_BACKSPACE: go_up(); return true;
    case AREOS_KEY_RIGHT: if (count > 0 && ramfs_is_dir(ids[sel])) open_selected(); return true;
    case AREOS_KEY_DELETE: delete_selected(); return true;
    case AREOS_KEY_F1 + 3: start_naming(M_RENAME); return true;   // F4 (F2 is "where am I" everywhere)
    default: break;
    }
    char ch = e->character;
    if (ch > 32 && ch <= 126 && count > 0 && !alt_held && !ctrl_held) {
        // type-ahead: the next name (after this one) that starts with this letter
        for (int k = 1; k <= count; k++) {
            int i = (sel + k) % count;
            if (to_lower(ramfs_name(ids[i])[0]) == to_lower(ch)) { select_index(i, true); return true; }
        }
        gui_announce("No match.");
        return true;
    }
    return false;
}

static void choose(int index) {
    if (index != B_DELETE) delete_armed = false;
    if (mode != M_BROWSE) {
        if (index == B_OK) finish_naming();
        else if (index == B_CANCEL) cancel_naming();
        return;
    }
    switch (index) {
    case LIST:
        if (click_y >= 0) {                       // a mouse click: choose the row it landed on
            int row = (click_y - LIST_Y - 4) / ROW_H + scroll;
            if (click_y >= LIST_Y + 4 && row >= 0 && row < count) {
                if (row == sel) open_selected(); else select_index(row, true);
            }
        } else open_selected();                   // Enter
        break;
    case B_UP: go_up(); break;
    case B_OPEN: open_selected(); break;
    case B_NEW_FOLDER: start_naming(M_NEW_FOLDER); break;
    case B_NEW_DOC: start_naming(M_NEW_DOC); break;
    case B_COPY: pick_up(false); break;
    case B_CUT: pick_up(true); break;
    case B_PASTE: paste(); break;
    case B_RENAME: start_naming(M_RENAME); break;
    case B_DELETE: delete_selected(); break;
    }
    request_redraw();
}

static void opened(void) {
    refresh();
    gui_announce("Files. Up and Down choose, Enter opens, Backspace goes up a folder. F4 renames, Delete deletes, Control C copies, Control X cuts, Control V pastes. Tab moves to the buttons.");
    say_folder();
}

static void wheel(int rows) {
    scroll += rows;       // build() keeps it in range
}

static int menu(struct menu_entry *list, int x, int y) {
    if (mode != M_BROWSE) return 0;
    refresh();
    int n = 0;
    bool on_row = count > 0;
    if (y >= 0) {          // the mouse: choose the row it's on
        int row = (y - LIST_Y - 4) / ROW_H + scroll;
        on_row = x >= LIST_X && x < content_w - LIST_X && y >= LIST_Y + 4 && y < LIST_Y + list_h() && row < count;
        if (on_row) select_index(row, true);
    }
    if (on_row) {
        list[n++] = (struct menu_entry){ "Open", ACTION(A_CONTENT, B_OPEN), false };
        list[n++] = (struct menu_entry){ "Copy", ACTION(A_CONTENT, B_COPY), false };
        list[n++] = (struct menu_entry){ "Cut", ACTION(A_CONTENT, B_CUT), false };
    }
    list[n++] = (struct menu_entry){ "Paste", ACTION(A_CONTENT, B_PASTE), !holding() };
    if (on_row) {
        list[n++] = (struct menu_entry){ "Rename", ACTION(A_CONTENT, B_RENAME), false };
        list[n++] = (struct menu_entry){ "Delete", ACTION(A_CONTENT, B_DELETE), false };
    }
    list[n++] = (struct menu_entry){ "New folder", ACTION(A_CONTENT, B_NEW_FOLDER), false };
    list[n++] = (struct menu_entry){ "New document", ACTION(A_CONTENT, B_NEW_DOC), false };
    return n;
}

const struct window_app app_files = {
    .title = "Files", .icon = ICON_FILES, .width = 920, .height = 520, .resizable = true,
    .build = build, .draw = draw, .key = key, .choose = choose, .opened = opened, .scroll = wheel, .menu = menu,
};
