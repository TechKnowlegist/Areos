// doom_sound.c - Doom's sound effects and music on AREOS.
//
// Up to 8 or so effects play at once. Each is a short recording stored in the
// game file. We mix them with the music and hand the result to AREOS.

#include <stdio.h>
#include <string.h>
#include "areos.h"
#include "deh_str.h"
#include "doomtype.h"
#include "i_sound.h"
#include "m_misc.h"
#include "w_wad.h"
#include "z_zone.h"

#define RATE        48000
#define CHANNELS    16
#define AHEAD       3200     // keep about 1/15 of a second ready

void opl_make_sound(int16_t *out, unsigned frames);
extern music_module_t music_opl_module;

static struct channel {
    const byte *data;        // 8-bit samples
    uint32_t length;
    uint64_t position, step; // in 1/65536ths of a sample
    int left, right;         // loudness, 0-127
} channels[CHANNELS];

static boolean use_prefix;
static boolean have_sound, music_on;
static int16_t music[AHEAD * 2], mixed[AHEAD * 2];
static int32_t sum[AHEAD * 2];

// ---- Effects ----

static snddevice_t effect_devices[] = {
    SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
    SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32,
};

static boolean effects_init(boolean prefix) {
    use_prefix = prefix;
    have_sound = areos_sound_room() > 0;
    return have_sound;
}
static void effects_shutdown(void) { }

static int effect_lump(sfxinfo_t *sfx) {
    char name[9];
    if (sfx->link != NULL) sfx = sfx->link;
    if (use_prefix) M_snprintf(name, sizeof(name), "ds%s", DEH_String(sfx->name));
    else M_StringCopy(name, DEH_String(sfx->name), sizeof(name));
    return W_GetNumForName(name);
}

static void set_loudness(int channel, int volume, int side) {
    if (channel < 0 || channel >= CHANNELS) return;
    int left = ((254 - side) * volume) / 127, right = (side * volume) / 127;
    channels[channel].left = left < 0 ? 0 : left > 127 ? 127 : left;
    channels[channel].right = right < 0 ? 0 : right > 127 ? 127 : right;
}

static int effect_start(sfxinfo_t *sfx, int channel, int volume, int side) {
    if (channel < 0 || channel >= CHANNELS) return -1;
    channels[channel].data = NULL;
    int lump = sfx->lumpnum;
    const byte *data = W_CacheLumpNum(lump, PU_STATIC);
    int size = W_LumpLength(lump);
    // A header: 3, the speed, the length. Then samples, padded by 16 each side.
    if (size < 48 || data[0] != 3 || data[1] != 0) return -1;
    uint32_t speed = data[2] | (uint32_t)data[3] << 8;
    uint32_t length = data[4] | (uint32_t)data[5] << 8 | (uint32_t)data[6] << 16 | (uint32_t)data[7] << 24;
    if (length > (uint32_t)size - 8 || length <= 48) return -1;
    struct channel *c = &channels[channel];
    c->length = length - 32;
    c->position = 0;
    c->step = ((uint64_t)speed << 16) / RATE;
    set_loudness(channel, volume, side);
    c->data = data + 24;
    return channel;
}
static void effect_stop(int channel) {
    if (channel >= 0 && channel < CHANNELS) channels[channel].data = NULL;
}
static boolean effect_playing(int channel) {
    return channel >= 0 && channel < CHANNELS && channels[channel].data != NULL;
}

// Called for every picture drawn: top up AREOS's sound queue.
static void effects_update(void) {
    static uint32_t capacity = 0;
    static uint64_t music_ms = 0, music_made = 0;
    uint32_t room = areos_sound_room();
    if (room > capacity) capacity = room;
    uint32_t waiting = capacity - room;
    if (waiting >= AHEAD) return;
    uint32_t frames = AHEAD - waiting;

    memset(sum, 0, frames * 2 * sizeof(sum[0]));
    if (music_on) {
        uint64_t start = areos_time_ms();
        opl_make_sound(music, frames);
        music_ms += areos_time_ms() - start;
        music_made += frames;
        for (uint32_t i = 0; i < frames * 2; i++) sum[i] = music[i] * 2;
        // Pretending to be a music chip is hard work. On a slow (emulated)
        // processor the game matters more than its music.
        if (music_made > RATE * 2) {
            if (music_ms > 900) {
                music_on = false;
                areos_print("Music is off: this computer is too slow for it right now.\n");
            }
            music_ms = music_made = 0;
        }
    }
    for (int n = 0; n < CHANNELS; n++) {
        struct channel *c = &channels[n];
        if (c->data == NULL) continue;
        for (uint32_t i = 0; i < frames; i++) {
            uint32_t at = (uint32_t)(c->position >> 16);
            if (at + 1 >= c->length) { c->data = NULL; break; }
            int between = (int)(c->position & 0xFFFF);
            int sample = ((c->data[at] - 128) * (65536 - between) + (c->data[at + 1] - 128) * between) >> 8;
            sum[i * 2] += sample * c->left / 200;
            sum[i * 2 + 1] += sample * c->right / 200;
            c->position += c->step;
        }
    }
    for (uint32_t i = 0; i < frames * 2; i++) {
        int32_t v = sum[i];
        mixed[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    areos_sound_play(mixed, frames);
}

static void no_cache(sfxinfo_t *sounds, int count) { (void)sounds; (void)count; }

sound_module_t DG_sound_module = {
    effect_devices, arrlen(effect_devices), effects_init, effects_shutdown, effect_lump,
    effects_update, set_loudness, effect_start, effect_stop, effect_playing, no_cache,
};

// ---- Music: Chocolate Doom's player, switched on and off here ----

int use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;

static boolean music_init(void) {
    music_on = areos_sound_room() > 0 && music_opl_module.Init();
    return music_on;
}
static void music_shutdown(void) { if (music_on) { music_on = false; music_opl_module.Shutdown(); } }
static void music_volume(int v) { music_opl_module.SetMusicVolume(v); }
static void music_pause(void) { music_opl_module.PauseMusic(); }
static void music_resume(void) { music_opl_module.ResumeMusic(); }
static void *music_register(void *data, int length) { return music_opl_module.RegisterSong(data, length); }
static void music_unregister(void *song) { music_opl_module.UnRegisterSong(song); }
static void music_play(void *song, boolean again) { music_opl_module.PlaySong(song, again); }
static void music_stop(void) { music_opl_module.StopSong(); }
static boolean music_playing(void) { return music_opl_module.MusicIsPlaying(); }
static void music_poll(void) { }

music_module_t DG_music_module = {
    effect_devices, arrlen(effect_devices), music_init, music_shutdown, music_volume,
    music_pause, music_resume, music_register, music_unregister, music_play, music_stop,
    music_playing, music_poll,
};

void I_InitTimidityConfig(void) { }
