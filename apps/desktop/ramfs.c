// ramfs.c - files and folders, as Files and Notes see them (see ramfs.h).
//
// With a disk, this is a picture of what's on it: each folder is read the
// first time somebody looks inside, what's in a file is read when it's
// opened, and every change goes to the disk straight away. Without a disk,
// everything simply stays in memory.

#include "desktop.h"
#include "ramfs.h"

void *malloc(size_t size);
void free(void *p);
void *memcpy(void *to, const void *from, size_t n);

struct node {
    bool used;
    bool is_dir;
    int parent;
    uint32_t uid;
    char name[RAMFS_NAME_MAX];
    char *data;          // what's in it, once it's been read
    int64_t size;
    bool looked_inside;  // folders: have we read what's in it yet?
    struct ramfs_date date;
};

static bool have_disk = false;

static struct node nodes[RAMFS_MAX_NODES];
static uint32_t next_uid = 1;
static int64_t total_bytes = 0;   // held in memory

int ramfs_root(void) { return 0; }

bool ramfs_valid(int id) { return id >= 0 && id < RAMFS_MAX_NODES && nodes[id].used; }
bool ramfs_is_dir(int id) { return ramfs_valid(id) && nodes[id].is_dir; }
const char *ramfs_name(int id) { return ramfs_valid(id) ? nodes[id].name : ""; }
int ramfs_parent(int id) { return ramfs_valid(id) ? nodes[id].parent : -1; }
uint32_t ramfs_uid(int id) { return ramfs_valid(id) ? nodes[id].uid : 0; }

static bool same_name(const char *a, const char *b) {
    for (;; a++, b++) {
        if (to_lower(*a) != to_lower(*b)) return false;
        if (*a == '\0') return true;
    }
}

static int new_node(int dir, const char *name, bool is_dir);

static int disk_error(int error) {
    switch (error) {
    case AREOS_FILE_NOT_FOUND: return RAMFS_NOT_FOUND;
    case AREOS_FILE_EXISTS:    return RAMFS_EXISTS;
    case AREOS_FILE_FULL:      return RAMFS_FULL;
    case AREOS_FILE_BAD_NAME:  return RAMFS_BAD_NAME;
    default:                   return RAMFS_DISK_TROUBLE;
    }
}

static struct ramfs_date date_now(void) {
    struct areos_date_time t = areos_date_time();
    return (struct ramfs_date){ (uint16_t)t.year, (uint8_t)t.month, (uint8_t)t.day, (uint8_t)t.hour, (uint8_t)t.minute };
}

// Read a folder from the disk, the first time it's needed.
static void look_inside(int dir) {
    if (!have_disk || !nodes[dir].is_dir || nodes[dir].looked_inside) return;
    nodes[dir].looked_inside = true;
    char path[RAMFS_PATH_MAX];
    ramfs_path(dir, path, sizeof(path));
    int handle = areos_folder_open(path);
    if (handle < 0) return;
    struct areos_file_info info;
    while (areos_folder_next(handle, &info) == 1) {
        if (text_length(info.name) >= RAMFS_NAME_MAX) continue;
        int id = new_node(dir, info.name, info.is_folder);
        if (id < 0) break;
        nodes[id].size = (int64_t)info.size;
        nodes[id].date = (struct ramfs_date){ info.year, info.month, info.day, info.hour, info.minute };
    }
    areos_file_close(handle);
}

int ramfs_find(int dir, const char *name) {
    if (!ramfs_is_dir(dir)) return -1;
    look_inside(dir);
    for (int i = 0; i < RAMFS_MAX_NODES; i++) {
        if (nodes[i].used && i != 0 && nodes[i].parent == dir && same_name(nodes[i].name, name)) return i;
    }
    return -1;
}

bool ramfs_name_ok(const char *name) {
    int n = text_length(name);
    if (n == 0 || n >= RAMFS_NAME_MAX) return false;
    if (text_equal(name, ".") || text_equal(name, "..")) return false;
    bool all_space = true;
    for (int i = 0; i < n; i++) {
        char c = name[i];
        if (c < 32 || c > 126 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
        if (c != ' ') all_space = false;
    }
    return !all_space && name[0] != ' ' && name[n - 1] != ' ' && name[n - 1] != '.';
}

static int new_node(int dir, const char *name, bool is_dir) {
    for (int i = 1; i < RAMFS_MAX_NODES; i++) {
        if (!nodes[i].used) {
            struct node *n = &nodes[i];
            n->used = true; n->is_dir = is_dir; n->parent = dir; n->uid = next_uid++;
            text_copy(n->name, name, RAMFS_NAME_MAX);
            n->data = NULL; n->size = 0;
            n->looked_inside = !have_disk;
            n->date = date_now();
            return i;
        }
    }
    return RAMFS_FULL;
}

int ramfs_create(int dir, const char *name, bool is_dir) {
    if (!ramfs_is_dir(dir)) return RAMFS_NOT_DIR;
    if (!ramfs_name_ok(name)) return RAMFS_BAD_NAME;
    if (ramfs_find(dir, name) >= 0) return RAMFS_EXISTS;
    int id = new_node(dir, name, is_dir);
    if (id < 0 || !have_disk) return id;
    char path[RAMFS_PATH_MAX];
    ramfs_path(id, path, sizeof(path));
    int result;
    if (is_dir) {
        result = areos_folder_make(path);
        nodes[id].looked_inside = true;   // brand new, so it's empty
    } else {
        result = areos_file_open(path, AREOS_FILE_REPLACE);
        if (result >= 0) result = areos_file_close(result);
    }
    if (result < 0) {
        nodes[id].used = false;
        return disk_error(result);
    }
    return id;
}

int ramfs_child_count(int dir) {
    if (ramfs_is_dir(dir)) look_inside(dir);
    int n = 0;
    for (int i = 1; i < RAMFS_MAX_NODES; i++) if (nodes[i].used && nodes[i].parent == dir) n++;
    return n;
}

static int compare(int a, int b) {
    if (nodes[a].is_dir != nodes[b].is_dir) return nodes[a].is_dir ? -1 : 1;
    const char *x = nodes[a].name, *y = nodes[b].name;
    for (;; x++, y++) {
        char p = to_lower(*x), q = to_lower(*y);
        if (p != q) return p < q ? -1 : 1;
        if (*x == '\0') return 0;
    }
}

int ramfs_list(int dir, int *ids, int max) {
    if (ramfs_is_dir(dir)) look_inside(dir);
    int count = 0;
    for (int i = 1; i < RAMFS_MAX_NODES && count < max; i++) {
        if (!nodes[i].used || nodes[i].parent != dir) continue;
        int k = count++;
        while (k > 0 && compare(ids[k - 1], i) > 0) { ids[k] = ids[k - 1]; k--; }
        ids[k] = i;
    }
    return count;
}

static void drop_data(struct node *n) {
    if (n->data) { free(n->data); total_bytes -= n->size; }
    n->data = NULL;
}

// Remove a file, or a folder and everything in it.
static int remove_node(int id) {
    int result = RAMFS_OK;
    if (nodes[id].is_dir) {
        look_inside(id);
        for (int i = 1; i < RAMFS_MAX_NODES; i++) {
            if (nodes[i].used && nodes[i].parent == id) {
                int inner = remove_node(i);
                if (inner != RAMFS_OK) result = inner;
            }
        }
        if (result != RAMFS_OK) return result;   // something inside wouldn't go: keep the folder
    }
    if (have_disk) {
        char path[RAMFS_PATH_MAX];
        ramfs_path(id, path, sizeof(path));
        int error = areos_file_remove(path);
        if (error < 0 && error != AREOS_FILE_NOT_FOUND) return disk_error(error);
    }
    drop_data(&nodes[id]);
    nodes[id].used = false;
    return RAMFS_OK;
}

int ramfs_remove(int id) {
    if (!ramfs_valid(id)) return RAMFS_NOT_FOUND;
    if (id == 0) return RAMFS_PROTECTED;
    return remove_node(id);
}

int ramfs_rename(int id, const char *name) {
    if (!ramfs_valid(id)) return RAMFS_NOT_FOUND;
    if (id == 0) return RAMFS_PROTECTED;
    if (!ramfs_name_ok(name)) return RAMFS_BAD_NAME;
    int other = ramfs_find(nodes[id].parent, name);
    if (other >= 0 && other != id) return RAMFS_EXISTS;
    if (have_disk) {
        char from[RAMFS_PATH_MAX], to[RAMFS_PATH_MAX];
        ramfs_path(id, from, sizeof(from));
        ramfs_path(nodes[id].parent, to, sizeof(to));
        if (nodes[id].parent != 0) text_append(to, "/", sizeof(to));
        text_append(to, name, sizeof(to));
        int error = areos_file_rename(from, to);
        if (error < 0) return disk_error(error);
    }
    text_copy(nodes[id].name, name, RAMFS_NAME_MAX);
    return RAMFS_OK;
}

int ramfs_move(int id, int dir) {
    if (!ramfs_valid(id)) return RAMFS_NOT_FOUND;
    if (id == 0) return RAMFS_PROTECTED;
    if (!ramfs_is_dir(dir)) return RAMFS_NOT_DIR;
    if (nodes[id].parent == dir) return RAMFS_OK;
    if (ramfs_is_inside(dir, id)) return RAMFS_INSIDE;
    if (ramfs_find(dir, nodes[id].name) >= 0) return RAMFS_EXISTS;
    if (have_disk) {
        char from[RAMFS_PATH_MAX], to[RAMFS_PATH_MAX];
        ramfs_path(id, from, sizeof(from));
        ramfs_path(dir, to, sizeof(to));
        if (dir != 0) text_append(to, "/", sizeof(to));
        text_append(to, nodes[id].name, sizeof(to));
        int error = areos_file_rename(from, to);
        if (error < 0) return disk_error(error);
    }
    nodes[id].parent = dir;
    return RAMFS_OK;
}

// Copy what's in one file on the disk to another, a piece at a time.
static int copy_bytes(int from_id, int to_id) {
    static char piece[65536];
    char path[RAMFS_PATH_MAX];
    ramfs_path(from_id, path, sizeof(path));
    int from = areos_file_open(path, AREOS_FILE_READ);
    if (from < 0) return disk_error(from);
    ramfs_path(to_id, path, sizeof(path));
    int to = areos_file_open(path, AREOS_FILE_REPLACE);
    if (to < 0) { areos_file_close(from); return disk_error(to); }
    int result = RAMFS_OK;
    for (;;) {
        int64_t got = areos_file_read(from, piece, sizeof(piece));
        if (got < 0) { result = RAMFS_DISK_TROUBLE; break; }
        if (got == 0) break;
        int64_t put = areos_file_write(to, piece, (uint64_t)got);
        if (put != got) { result = disk_error((int)put); break; }
    }
    areos_file_close(from);
    if (areos_file_close(to) < 0 && result == RAMFS_OK) result = RAMFS_DISK_TROUBLE;
    return result;
}

int ramfs_copy(int id, int dir, const char *name) {
    if (!ramfs_valid(id)) return RAMFS_NOT_FOUND;
    if (id == 0) return RAMFS_PROTECTED;
    if (nodes[id].is_dir && ramfs_is_inside(dir, id)) return RAMFS_INSIDE;
    int made = ramfs_create(dir, name, nodes[id].is_dir);
    if (made < 0) return made;
    int result = RAMFS_OK;
    if (nodes[id].is_dir) {
        look_inside(id);
        for (int i = 1; i < RAMFS_MAX_NODES && result == RAMFS_OK; i++) {
            if (nodes[i].used && nodes[i].parent == id) {
                int inner = ramfs_copy(i, made, nodes[i].name);
                if (inner < 0) result = inner;
            }
        }
    } else if (have_disk) {
        result = copy_bytes(id, made);
        nodes[made].size = nodes[id].size;
    } else {
        result = ramfs_write(made, ramfs_data(id), (int)nodes[id].size);
    }
    if (result != RAMFS_OK) { remove_node(made); return result; }
    return made;
}

struct ramfs_date ramfs_date(int id) {
    return ramfs_valid(id) ? nodes[id].date : (struct ramfs_date){ 0 };
}

bool ramfs_on_disk(void) { return have_disk; }

int64_t ramfs_size(int id) {
    if (!ramfs_valid(id)) return 0;
    return nodes[id].is_dir ? ramfs_child_count(id) : nodes[id].size;
}

const char *ramfs_data(int id) {
    if (!ramfs_valid(id) || nodes[id].is_dir) return "";
    struct node *n = &nodes[id];
    if (n->data == NULL && have_disk && n->size > 0 && n->size <= RAMFS_MAX_FILE) {
        char path[RAMFS_PATH_MAX];
        ramfs_path(id, path, sizeof(path));
        int handle = areos_file_open(path, AREOS_FILE_READ);
        if (handle < 0) return "";
        char *data = malloc((size_t)n->size);
        int64_t got = data ? areos_file_read(handle, data, (uint64_t)n->size) : -1;
        areos_file_close(handle);
        if (got != n->size) { free(data); return ""; }
        n->data = data;
        total_bytes += n->size;
    }
    return n->data ? n->data : "";
}

int ramfs_write(int id, const char *data, int length) {
    if (!ramfs_valid(id) || nodes[id].is_dir) return RAMFS_NOT_FOUND;
    if (length < 0) length = 0;
    if (length > RAMFS_MAX_FILE) return RAMFS_TOO_BIG;
    if (!have_disk && total_bytes - nodes[id].size + length > RAMFS_MAX_TOTAL) return RAMFS_FULL;
    char *copy = NULL;
    if (length > 0) {
        copy = malloc((size_t)length);
        if (!copy) return RAMFS_FULL;
        memcpy(copy, data, (size_t)length);
    }
    if (have_disk) {
        // Write beside the old file first, so a problem half way can't ruin it.
        char path[RAMFS_PATH_MAX], fresh[RAMFS_PATH_MAX];
        ramfs_path(id, path, sizeof(path));
        text_copy(fresh, path, sizeof(fresh));
        text_append(fresh, ".saving", sizeof(fresh));
        int handle = areos_file_open(fresh, AREOS_FILE_REPLACE);
        int64_t put = handle < 0 ? handle : length > 0 ? areos_file_write(handle, data, (uint64_t)length) : 0;
        if (handle >= 0 && areos_file_close(handle) < 0 && put >= 0) put = AREOS_FILE_FAILED;
        int moved = 0;
        if (put == length) {
            areos_file_remove(path);
            moved = areos_file_rename(fresh, path);
        }
        if (put != length || moved < 0) {
            if (put != length) areos_file_remove(fresh);
            free(copy);
            return disk_error(put < 0 ? (int)put : moved);
        }
    }
    drop_data(&nodes[id]);
    nodes[id].date = date_now();
    nodes[id].data = copy;
    nodes[id].size = length;
    total_bytes += length;
    return RAMFS_OK;
}

bool ramfs_is_inside(int id, int ancestor) {
    for (int guard = 0; ramfs_valid(id) && guard < RAMFS_MAX_NODES; guard++) {
        if (id == ancestor) return true;
        id = nodes[id].parent;
    }
    return false;
}

void ramfs_path(int id, char *out, int max) {
    int chain[32], depth = 0;
    for (int guard = 0; ramfs_valid(id) && id != 0 && depth < 32 && guard < 64; guard++) {
        chain[depth++] = id;
        id = nodes[id].parent;
    }
    out[0] = '\0';
    if (depth == 0) { text_copy(out, "/", max); return; }
    for (int i = depth - 1; i >= 0; i--) {
        text_append(out, "/", max);
        text_append(out, nodes[chain[i]].name, max);
    }
}

void ramfs_unique_name(int dir, const char *base, const char *ext, char *out, int max) {
    for (int n = 1; n < 1000; n++) {
        text_copy(out, base, max);
        if (n > 1) { text_append(out, " ", max); text_append_number(out, n, max); }
        text_append(out, ext, max);
        if (ramfs_find(dir, out) < 0) return;
    }
}

const char *ramfs_error_words(int error) {
    switch (error) {
    case RAMFS_EXISTS: return "Something with that name is already here.";
    case RAMFS_FULL: return "There is no room left.";
    case RAMFS_BAD_NAME: return "That isn't a good name. Use letters, numbers and spaces, without slashes.";
    case RAMFS_NOT_FOUND: return "That isn't there any more.";
    case RAMFS_NOT_DIR: return "That isn't a folder.";
    case RAMFS_TOO_BIG: return "That file is too big.";
    case RAMFS_PROTECTED: return "The top folder can't be changed.";
    case RAMFS_DISK_TROUBLE: return "The disk had a problem doing that.";
    case RAMFS_INSIDE: return "A folder can't go inside itself.";
    }
    return "Done.";
}

void ramfs_init(void) {
    static bool done = false;
    if (done) return;
    done = true;
    struct areos_disk_info disk = { 0 };
    areos_disk_info(&disk);
    have_disk = disk.state == 1 || disk.state == 2;
    nodes[0].used = true; nodes[0].is_dir = true; nodes[0].parent = -1; nodes[0].uid = next_uid++;
    nodes[0].looked_inside = !have_disk;
    text_copy(nodes[0].name, "Files", RAMFS_NAME_MAX);

    // The folders everyone gets. Only the first time: if you delete one, it stays gone.
    if (have_disk && ramfs_find(0, "System") >= 0 && ramfs_find(ramfs_find(0, "System"), "ready") >= 0) return;
    int documents = ramfs_create(0, "Documents", true);
    ramfs_create(0, "Apps", true);
    ramfs_create(0, "Games", true);
    int welcome = ramfs_create(documents >= 0 ? documents : 0, "Welcome.txt", false);
    if (welcome > 0) {
        static const char on_disk[] =
            "Welcome to AREOS!\n"
            "\n"
            "Your files live here. Everything you save is kept on the disk, so it's still here after a restart.\n"
            "\n"
            "Documents is where Notes saves.\n"
            "Apps is for programs: put a .arx file in it and open it from here.\n"
            "Games has Doom's saved games. If you own Doom, put doom.wad in Games, Doom.\n";
        static const char in_memory[] =
            "Welcome to AREOS!\n"
            "\n"
            "Your files live here. This computer has no AREOS disk, so they're kept in memory:\n"
            "they stay until you open another app or turn AREOS off.\n";
        if (have_disk) ramfs_write(welcome, on_disk, (int)sizeof(on_disk) - 1);
        else ramfs_write(welcome, in_memory, (int)sizeof(in_memory) - 1);
    }
    if (have_disk) {
        int system = ramfs_find(0, "System");
        if (system < 0) system = ramfs_create(0, "System", true);
        if (system >= 0) ramfs_create(system, "ready", false);
    }
}
