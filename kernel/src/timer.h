// timer.h - AREOS's clock.
//
// The clock "ticks" 1000 times a second, so each tick is one millisecond.
// Doom uses this to run at the right speed.

#ifndef AREOS_TIMER_H
#define AREOS_TIMER_H

#include <stdint.h>

#define TIMER_HZ 1000  // ticks per second

void timer_init(void);

// Called on every tick by the clock driver, with interrupts off.
void timer_on_tick(void);

// Milliseconds since AREOS started.
uint64_t timer_ms(void);

// Wait this many milliseconds. The CPU rests while waiting.
void timer_sleep_ms(uint64_t ms);

#endif
