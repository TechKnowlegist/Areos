// interrupts.h - how the CPU tells AREOS that something happened.
//
// An interrupt is either a CPU error (dividing by zero, a bad address), a
// piece of hardware asking for attention (the timer, the keyboard), or a
// program making a system call. How they arrive depends on the processor:
//   x86-64:  src/arch/x86_64/idt.c and interrupts.S
//   ARM64:   src/arch/aarch64/exceptions.c and vectors.S

#ifndef AREOS_INTERRUPTS_H
#define AREOS_INTERRUPTS_H

#include <stdint.h>
#include "arch.h"      // struct interrupt_frame: the registers saved at that moment

#define IRQ_TIMER     0             // hardware interrupt numbers ("IRQs")
#define IRQ_KEYBOARD  1

// CPU errors are numbered the way x86 does it, on every processor, so the
// error messages are the same everywhere.
#define ERROR_BREAKPOINT      3
#define ERROR_BAD_INSTRUCTION 6
#define ERROR_PROTECTION      13
#define ERROR_PAGE_FAULT      14
#define ERROR_ALIGNMENT       17

typedef void (*irq_handler)(struct interrupt_frame *frame);

// Get the CPU and the interrupt controller ready. Interrupts stay off until
// interrupts_enable().
void interrupts_init(void);

// Run `handler` whenever hardware interrupt `irq` fires.
void irq_set_handler(int irq, irq_handler handler);

// Print every saved register (for the crash screen).
void frame_print_registers(const struct interrupt_frame *frame);

#endif
