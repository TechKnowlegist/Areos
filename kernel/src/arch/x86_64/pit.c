// pit.c - the PC's timer chip.
//
// The PIT (Programmable Interval Timer) can "tick" at a steady rate. We set
// it to 1000 ticks a second, so each tick is one millisecond.

#include "timer.h"
#include "interrupts.h"
#include "io.h"

#define PIT_CHANNEL0     0x40
#define PIT_COMMAND      0x43
#define PIT_BASE_HZ      1193182  // the PIT's built-in crystal speed
#define PIT_MODE_SQUARE  0x36     // channel 0, low+high byte, square wave

// "volatile" because the timer interrupt changes it behind the code's back.
static volatile uint64_t ticks = 0;

static void on_tick(struct interrupt_frame *frame) {
    (void)frame;
    ticks++;
    timer_on_tick();
}

void timer_init(void) {
    uint16_t divisor = PIT_BASE_HZ / TIMER_HZ;
    outb(PIT_COMMAND, PIT_MODE_SQUARE);
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)(divisor >> 8));
    irq_set_handler(IRQ_TIMER, on_tick);
}

uint64_t timer_ms(void) {
    return ticks * 1000 / TIMER_HZ;
}
