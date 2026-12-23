// sound.c - the sound card driver (Intel AC'97, which QEMU can pretend to be).
//
// How an AC'97 card plays sound: we give it a list of 32 buffers in memory
// (the "buffer descriptor list"). It reads them one after another by itself
// ("DMA") and plays them, then goes round again. Our job is to keep the
// buffers just ahead of it topped up with sound, or with silence.
//
// The card plays 48,000 stereo samples a second. The speech engine makes
// 16,000 mono samples a second, so each one is turned into three, smoothly.
//
// Sound waits in a "ring" (sound_queue adds to it); the timer tick moves
// it into the card's buffers.
//
// How far ahead to stay? Some computers (Windows ones especially) take sound
// in big gulps, and if the card reaches the end of what we've filled, it stops
// and there's a gap. So every time that happens we stay further ahead. That
// would make speech slow to start, so when there's something new to say, any
// silence already waiting in the card's buffers is written over.

#include "sound.h"
#include "pci.h"
#include "pmm.h"
#include "io.h"
#include "cpu.h"
#include "timer.h"

#define AC97_VENDOR 0x8086
#define AC97_DEVICE 0x2415

// Mixer registers (first block of ports, "NAM").
#define MIXER_RESET          0x00
#define MIXER_MASTER_VOLUME  0x02
#define MIXER_PCM_VOLUME     0x18
// Bus master registers (second block, "NABM"), for PCM out (the speakers).
#define PO_BUFFER_LIST       0x10   // 32-bit: where the buffer list is
#define PO_CURRENT           0x14   // 8-bit: buffer being played now
#define PO_LAST_VALID        0x15   // 8-bit: last buffer we've filled
#define PO_STATUS            0x16   // 16-bit
#define PO_CONTROL           0x1B   // 8-bit
#define GLOBAL_CONTROL       0x2C   // 32-bit
#define CONTROL_RUN          0x01
#define CONTROL_RESET        0x02
#define STATUS_HALTED        0x01

#define BUFFER_COUNT   32
#define BUFFER_FRAMES  768                      // 16 ms of stereo sound at 48 kHz
#define BUFFER_SAMPLES (BUFFER_FRAMES * 2)      // left + right
#define AHEAD_START    6                        // buffers filled ahead of the card (~96 ms)
#define AHEAD_MOST     14                       // never more than this (~224 ms)
#define UNTOUCHABLE    2                        // the card may be about to play these: leave them be
#define TICKS_APART    4                        // look at the card every 4 ms
#define ENOUGH_SPEECH  256                      // samples of speech that fill one buffer

struct buffer_entry {
    uint32_t address;     // physical address of the buffer
    uint16_t samples;     // how many 16-bit samples it holds
    uint16_t flags;
} __attribute__((packed));

static bool ready = false;
static uint16_t mixer, bus;               // the two port blocks
static struct buffer_entry *list;         // the buffer descriptor list
static int16_t *buffers[BUFFER_COUNT];
static int last_filled;
static int keep_ahead = AHEAD_START;
static bool quiet[BUFFER_COUNT];          // nothing but silence in this buffer?

// Speech waiting to be played: 16 kHz mono.
#define RING_SIZE 32768                   // about 2 seconds
static int16_t ring[RING_SIZE];
static volatile uint32_t ring_read = 0, ring_write = 0;
static int16_t previous_sample = 0;       // for smoothing between samples
static volatile bool flush_requested = false;
static volatile uint64_t last_queued_ms = 0;

// Sound from a program (a game, say): 48 kHz stereo, mixed in with speech.
#define APP_RING_FRAMES 8192             // about a sixth of a second
static int16_t app_ring[APP_RING_FRAMES * 2];
static volatile uint32_t app_read = 0, app_write = 0;   // counted in frames, never wrapped

uint32_t sound_app_room(void) {
    return ready ? APP_RING_FRAMES - (app_write - app_read) : 0;
}

void sound_app_queue(const int16_t *samples, uint32_t frames) {
    uint32_t w = app_write;
    for (uint32_t i = 0; i < frames; i++, w++) {
        uint32_t at = w % APP_RING_FRAMES * 2;
        app_ring[at] = samples[i * 2];
        app_ring[at + 1] = samples[i * 2 + 1];
    }
    app_write = w;
}

void sound_app_stop(void) {
    app_read = app_write;
}

static int16_t mix(int32_t a, int32_t b) {
    int32_t sum = a + b;
    return (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
}

bool sound_init(void) {
    struct pci_device card;
    if (!pci_find(AC97_VENDOR, AC97_DEVICE, &card)) {
        return false;
    }
    pci_enable_io_and_dma(card);
    mixer = pci_io_base(card, 0);
    bus = pci_io_base(card, 1);

    // Wake the card up ("cold reset" off), then reset the mixer.
    outl(bus + GLOBAL_CONTROL, 0x00000002);
    timer_sleep_ms(20);
    outw(mixer + MIXER_RESET, 1);
    timer_sleep_ms(5);
    outw(mixer + MIXER_MASTER_VOLUME, 0x0000);   // full volume, not muted
    outw(mixer + MIXER_PCM_VOLUME, 0x0808);      // normal level

    // One page for the list, and one for every 2 buffers (3 KB each).
    list = pmm_alloc_pages(1);
    if (list == NULL) return false;
    for (int i = 0; i < BUFFER_COUNT; i++) {
        buffers[i] = pmm_alloc_pages(1);
        if (buffers[i] == NULL) return false;
        for (int s = 0; s < BUFFER_SAMPLES; s++) buffers[i][s] = 0;
        list[i].address = (uint32_t)pmm_physical_address(buffers[i]);
        list[i].samples = BUFFER_SAMPLES;
        list[i].flags = 0;
    }

    // Reset the PCM-out engine, point it at our list and start it.
    outb(bus + PO_CONTROL, CONTROL_RESET);
    for (int tries = 0; tries < 1000 && (inb(bus + PO_CONTROL) & CONTROL_RESET); tries++) { }
    outl(bus + PO_BUFFER_LIST, (uint32_t)pmm_physical_address(list));
    for (int i = 0; i < BUFFER_COUNT; i++) quiet[i] = true;
    last_filled = keep_ahead;
    outb(bus + PO_LAST_VALID, (uint8_t)last_filled);
    outb(bus + PO_CONTROL, CONTROL_RUN);
    ready = true;
    return true;
}

bool sound_available(void) {
    return ready;
}

uint32_t sound_room(void) {
    return RING_SIZE - 1 - (ring_write - ring_read) % RING_SIZE;
}

bool sound_busy(void) {
    return ring_read != ring_write;
}

void sound_queue(const int16_t *samples, uint32_t count) {
    uint32_t w = ring_write;
    for (uint32_t i = 0; i < count; i++) {
        ring[w] = samples[i];
        w = (w + 1) % RING_SIZE;
    }
    ring_write = w;
    last_queued_ms = timer_ms();
}

void sound_set_volume(int percent) {
    if (!ready) return;
    if (percent <= 0) {
        outw(mixer + MIXER_MASTER_VOLUME, 0x8000);   // mute
        return;
    }
    if (percent > 100) percent = 100;
    // The card counts "how much quieter" in 1.5 dB steps, 0-31.
    uint16_t quieter = (uint16_t)((100 - percent) * 31 / 100);
    outw(mixer + MIXER_MASTER_VOLUME, (uint16_t)((quieter << 8) | quieter));
}

void sound_flush(void) {
    ring_read = ring_write;      // what's in the card's buffers goes at the next tick
    flush_requested = true;
}

// Fill one card buffer: three output frames for every speech sample,
// blending from the previous sample to the next so it sounds smooth.
// True if there was nothing to put in it.
static bool fill(int16_t *out, bool with_speech) {
    uint32_t r = ring_read;
    uint32_t end = with_speech ? ring_write : r;
    bool nothing = r == end;
    for (int frame = 0; frame < BUFFER_FRAMES; frame += 3) {
        int32_t next = previous_sample;
        if (r != end) {
            next = ring[r];
            r = (r + 1) % RING_SIZE;
        } else {
            next = previous_sample - previous_sample / 8;   // fade to silence, no click
            if (next > -8 && next < 8) next = 0;
        }
        int32_t a = previous_sample;
        int16_t s1 = (int16_t)((2 * a + next) / 3);
        int16_t s2 = (int16_t)((a + 2 * next) / 3);
        int16_t s3 = (int16_t)next;
        int16_t *o = out + frame * 2;
        o[0] = s1; o[1] = s1;
        o[2] = s2; o[3] = s2;
        o[4] = s3; o[5] = s3;
        previous_sample = (int16_t)next;
    }
    ring_read = r;

    uint32_t from = app_read, waiting = app_write - from;
    if (waiting > BUFFER_FRAMES) waiting = BUFFER_FRAMES;
    for (uint32_t i = 0; i < waiting; i++) {
        uint32_t at = (from + i) % APP_RING_FRAMES * 2;
        out[i * 2] = mix(out[i * 2], app_ring[at]);
        out[i * 2 + 1] = mix(out[i * 2 + 1], app_ring[at + 1]);
    }
    app_read = from + waiting;
    return nothing && waiting == 0;
}

// Is there speech worth putting in a buffer? A full buffer of it, or whatever
// is left once the speech engine has stopped adding more. (Half-filling one
// in the middle of a word would make a click.)
static bool speech_waiting(void) {
    uint32_t waiting = (ring_write - ring_read) % RING_SIZE;
    return waiting >= ENOUGH_SPEECH || (waiting > 0 && timer_ms() - last_queued_ms >= 12);
}

static int ahead_of(int current) {
    return (last_filled - current) & 31;
}

void sound_tick(void) {
    static int ticks = 0;
    if (!ready || ++ticks < TICKS_APART) return;
    ticks = 0;

    bool stopped = (inw(bus + PO_STATUS) & STATUS_HALTED) != 0;
    int current = inb(bus + PO_CURRENT) & 31;
    if (stopped) {
        // It played everything we'd filled. Carry on from there, and stay
        // further ahead from now on.
        last_filled = current;
        if (keep_ahead < AHEAD_MOST) keep_ahead += 2;
    } else if (ahead_of(current) > AHEAD_MOST) {
        last_filled = current;      // it got past us somehow: catch up
    }
    int filled_before = last_filled;

    // Take back buffers the card hasn't got to yet: all the speech, if we've
    // been told to be quiet, or silence, if there's now something to say.
    bool hush = flush_requested, talk = speech_waiting();
    flush_requested = false;
    if (hush || talk) {
        while (ahead_of(current) > UNTOUCHABLE && (hush || quiet[last_filled])) {
            last_filled = (last_filled - 1) & 31;
        }
        if (last_filled != filled_before) previous_sample = buffers[last_filled][BUFFER_SAMPLES - 1];
    }

    bool changed = false;
    while (ahead_of(current) < keep_ahead) {
        last_filled = (last_filled + 1) & 31;
        quiet[last_filled] = fill(buffers[last_filled], speech_waiting());
        changed = true;
    }
    // Tell the card once, after everything's ready. This also starts it again
    // if it had stopped. (Pressing "run" again instead would send it round all
    // the old buffers, repeating what was said before.)
    if (stopped) outw(bus + PO_STATUS, 0x1C);    // clear its status flags
    if (changed) {
        cpu_device_barrier();   // the sound must be in memory before we say so
        outb(bus + PO_LAST_VALID, (uint8_t)last_filled);
    }
}
