// opl_areos.c - playing Doom's music on AREOS.
//
// Doom's music is a list of notes for the "OPL" chip on 1990s sound cards.
// opl3.c pretends to be that chip; i_oplmusic.c tells it which notes to play.
// This file sits between them and keeps time: it makes sound up to the
// moment the next note is due, lets i_oplmusic.c play it, and carries on.

#include <stdint.h>
#include <stdlib.h>
#include "opl.h"
#include "opl3.h"
#include "opl_queue.h"

#define RATE 48000

static opl_callback_queue_t *queue;
static opl3_chip chip;
static uint64_t time_us, paused_us;
static int paused;

opl_init_result_t OPL_Init(unsigned int port_base) {
    (void)port_base;
    queue = OPL_Queue_Create();
    time_us = paused_us = 0;
    paused = 0;
    OPL3_Reset(&chip, RATE);
    return OPL_INIT_OPL3;
}

void OPL_Shutdown(void) {
    if (queue != NULL) OPL_Queue_Destroy(queue);
    queue = NULL;
}

void OPL_SetSampleRate(unsigned int rate) { (void)rate; }
void OPL_WriteRegister(int reg, int value) { OPL3_WriteRegBuffered(&chip, (Bit16u)reg, (Bit8u)value); }

// The start-up sequence Doom itself uses, quirks included.
static void clear_registers(int bank) {
    int r;
    for (r = OPL_REGS_LEVEL; r <= OPL_REGS_LEVEL + OPL_NUM_OPERATORS; r++) OPL_WriteRegister(r | bank, 0x3f);
    for (r = OPL_REGS_ATTACK; r <= OPL_REGS_WAVEFORM + OPL_NUM_OPERATORS; r++) OPL_WriteRegister(r | bank, 0x00);
    for (r = 1; r < OPL_REGS_LEVEL; r++) OPL_WriteRegister(r | bank, 0x00);
}

void OPL_InitRegisters(int opl3) {
    clear_registers(0);
    OPL_WriteRegister(OPL_REG_TIMER_CTRL, 0x60);
    OPL_WriteRegister(OPL_REG_TIMER_CTRL, 0x80);
    OPL_WriteRegister(OPL_REG_WAVEFORM_ENABLE, 0x20);
    if (opl3) {
        OPL_WriteRegister(OPL_REG_NEW, 0x01);
        clear_registers(0x100);
    }
    OPL_WriteRegister(OPL_REG_FM_MODE, 0x40);
    if (opl3) OPL_WriteRegister(OPL_REG_NEW, 0x01);
}

void OPL_SetCallback(uint64_t us, opl_callback_t callback, void *data) {
    OPL_Queue_Push(queue, callback, data, time_us - paused_us + us);
}
void OPL_AdjustCallbacks(float factor) { OPL_Queue_AdjustCallbacks(queue, time_us, factor); }
void OPL_ClearCallbacks(void) { OPL_Queue_Clear(queue); }
void OPL_Lock(void) { }      // everything happens in one thread here
void OPL_Unlock(void) { }
void OPL_SetPaused(int now_paused) { paused = now_paused; }

// Make `frames` of 48 kHz stereo music.
void opl_make_sound(int16_t *out, unsigned frames) {
    while (frames > 0) {
        uint64_t now = frames;
        if (!paused && !OPL_Queue_IsEmpty(queue)) {
            uint64_t due = OPL_Queue_Peek(queue) + paused_us;
            uint64_t wait = due > time_us ? ((due - time_us) * RATE + OPL_SECOND - 1) / OPL_SECOND : 0;
            if (wait < now) now = wait;
        }
        OPL3_GenerateStream(&chip, out, (Bit32u)now);
        out += now * 2;
        frames -= (unsigned)now;

        uint64_t us = now * OPL_SECOND / RATE;
        time_us += us;
        if (paused) paused_us += us;
        // Rounding can leave us a hair short of the next note: don't get stuck.
        uint64_t reached = time_us + (now == 0 ? OPL_SECOND / RATE + 1 : 21);
        while (!OPL_Queue_IsEmpty(queue) && !paused && OPL_Queue_Peek(queue) + paused_us <= reached) {
            opl_callback_t callback;
            void *data;
            if (!OPL_Queue_Pop(queue, &callback, &data)) break;
            callback(data);
        }
    }
}
