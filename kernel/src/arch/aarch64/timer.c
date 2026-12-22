// timer.c - the clock on ARM64.
//
// Every ARM64 processor has a counter built in that goes up at a steady
// rate, and an alarm that rings when the counter reaches a number we choose.
// We set the alarm one millisecond ahead each time it rings. AREOS keeps time
// by the counter itself, so a late alarm never makes the clock run slow.

#include "timer.h"
#include "interrupts.h"
#include "thread.h"
#include "virtio_input.h"

static uint64_t counts_per_second;
static uint64_t counts_per_tick;
static uint64_t started_at;
static uint64_t next_alarm;

static uint64_t counter(void) {
    cpu_settle();   // or the processor may read it early
    return cpu_read_register(cntvct_el0);
}

static void on_tick(struct interrupt_frame *frame) {
    (void)frame;
    next_alarm += counts_per_tick;
    uint64_t now = counter();
    if (next_alarm <= now) {
        next_alarm = now + counts_per_tick;   // we fell behind: skip the missed ticks
    }
    cpu_write_register(cntv_cval_el0, next_alarm);
    cpu_settle();
    if (virtio_input_poll()) {
        thread_wake_main();   // a key or the mouse: something may want to react
    }
    timer_on_tick();
}

void timer_init(void) {
    counts_per_second = cpu_read_register(cntfrq_el0);
    counts_per_tick = counts_per_second / TIMER_HZ;
    started_at = counter();
    next_alarm = started_at + counts_per_tick;
    irq_set_handler(IRQ_TIMER, on_tick);
    cpu_write_register(cntv_cval_el0, next_alarm);
    cpu_write_register(cntv_ctl_el0, 1);     // alarm on
    // Let programs read the counter too (the browser uses it for randomness).
    cpu_write_register(cntkctl_el1, cpu_read_register(cntkctl_el1) | (1u << 1));
    cpu_settle();
}

uint64_t timer_ms(void) {
    if (counts_per_second == 0) {
        return 0;   // the clock hasn't started yet
    }
    uint64_t passed = counter() - started_at;
    return passed / counts_per_second * 1000 + passed % counts_per_second * 1000 / counts_per_second;
}
