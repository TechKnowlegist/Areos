// timer.c - what AREOS does as time passes.
//
// The clock itself depends on the machine: src/arch/x86_64/pit.c on PCs,
// src/arch/aarch64/timer.c on ARM.

#include "net.h"
#include "speech.h"
#include "splash.h"
#include "thread.h"
#include "timer.h"

void timer_on_tick(void) {
    splash_tick();   // keep the start-up planet moving
    speech_tick();   // keep the sound card fed, speak paused lines
    net_tick();      // pick up network packets, resend lost ones
}

void timer_sleep_ms(uint64_t ms) {
    uint64_t wake_at = timer_ms() + ms;
    while (timer_ms() < wake_at) {
        thread_idle(wake_at);  // rest (and let speech work) until the next interrupt
    }
}
