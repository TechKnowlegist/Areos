// settings.c - your choices, kept on the disk (if there is one).

#include "settings.h"
#include "storage.h"
#include "timer.h"

#define SETTINGS_FOLDER "/System"
#define SETTINGS_FILE   "/System/settings.dat"
#define SAVE_DELAY_MS   700       // wait for a slider to stop moving before saving

// Everything starts at 0, except the voice: 3 is Kal, the classic robot.
static uint64_t values[SETTINGS_COUNT] = { [SETTING_SPEECH_VOICE] = 3 };
static bool changed = false;
static uint64_t changed_at = 0;

void settings_load(void) {
    int64_t handle = storage_open(SETTINGS_FILE, FILE_READ);
    if (handle < 0) {
        return;   // the first time, or no disk
    }
    uint64_t saved[SETTINGS_COUNT];
    if (storage_read((int)handle, saved, sizeof(saved)) == sizeof(saved)) {
        for (int i = 0; i < SETTINGS_COUNT; i++) values[i] = saved[i];
    }
    storage_close((int)handle);
    values[SETTING_RETURN_TO] = 0;   // that was about last time
}

void settings_save(bool now) {
    if (!changed || (!now && timer_ms() - changed_at < SAVE_DELAY_MS)) {
        return;
    }
    changed = false;
    storage_make_folder(SETTINGS_FOLDER);
    int64_t handle = storage_open(SETTINGS_FILE, FILE_REPLACE);
    if (handle < 0) {
        return;
    }
    storage_write((int)handle, values, sizeof(values));
    storage_close((int)handle);
}

bool settings_get(uint64_t id, uint64_t *value) {
    if (id >= SETTINGS_COUNT) {
        return false;
    }
    *value = values[id];
    return true;
}

bool settings_set(uint64_t id, uint64_t value) {
    if (id >= SETTINGS_COUNT) {
        return false;
    }
    if (values[id] != value) {
        values[id] = value;
        if (id != SETTING_RETURN_TO) {
            changed = true;
            changed_at = timer_ms();
        }
    }
    return true;
}
