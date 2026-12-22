// exceptions.c - interrupts on ARM64.
//
// Errors, system calls and hardware all arrive here from vectors.S. For
// errors, the processor describes what happened in a register called ESR.

#include "interrupts.h"
#include "console.h"
#include "gic.h"
#include "panic.h"
#include "process.h"
#include "syscall.h"
#include "thread.h"

// What ESR's top bits (the "exception class") can say.
#define CLASS_UNKNOWN            0x00
#define CLASS_SYSTEM_CALL        0x15
#define CLASS_BAD_CODE_PROGRAM   0x20   // tried to run code at a bad address
#define CLASS_BAD_CODE_KERNEL    0x21
#define CLASS_CODE_ALIGNMENT     0x22
#define CLASS_BAD_DATA_PROGRAM   0x24   // read or wrote a bad address
#define CLASS_BAD_DATA_KERNEL    0x25
#define CLASS_STACK_ALIGNMENT    0x26
#define CLASS_BREAKPOINT         0x3C

#define AREOS_CALL_MARK 0xA5   // programs use "svc 0xA5" to call AREOS

static irq_handler irq_handlers[16];

extern char exception_vectors[];

void interrupts_init(void) {
    cpu_write_register(vbar_el1, (uint64_t)exception_vectors);
    cpu_settle();
    gic_init();
}

void irq_set_handler(int irq, irq_handler handler) {
    irq_handlers[irq] = handler;
}

// Turn ARM's description into the error numbers AREOS uses everywhere.
static uint64_t error_number(uint64_t esr) {
    switch (esr >> 26 & 0x3F) {
    case CLASS_UNKNOWN:          return ERROR_BAD_INSTRUCTION;
    case CLASS_BREAKPOINT:       return ERROR_BREAKPOINT;
    case CLASS_CODE_ALIGNMENT:
    case CLASS_STACK_ALIGNMENT:  return ERROR_ALIGNMENT;
    case CLASS_BAD_CODE_PROGRAM:
    case CLASS_BAD_CODE_KERNEL:
        return ERROR_PAGE_FAULT;
    case CLASS_BAD_DATA_PROGRAM:
    case CLASS_BAD_DATA_KERNEL:
        return (esr & 0x3F) == 0x21 ? ERROR_ALIGNMENT : ERROR_PAGE_FAULT;
    default:                     return ERROR_PROTECTION;
    }
}

static struct interrupt_frame *hardware_interrupt(struct interrupt_frame *frame) {
    uint32_t token = gic_acknowledge();
    uint32_t line = token & 0x3FF;
    if (line >= GIC_LINE_NONE) {
        return frame;   // a false alarm
    }
    int irq = IRQ_KEYBOARD;   // anything that isn't the clock counts as "something to react to"
    if (line == GIC_LINE_TIMER) {
        irq = IRQ_TIMER;
        if (irq_handlers[IRQ_TIMER] != NULL) {
            irq_handlers[IRQ_TIMER](frame);
        }
    }
    gic_finish(token);
    return thread_schedule(frame, irq);
}

// Called by vectors.S. Returns the saved registers to carry on with
// (another thread's, if it's time to switch).
struct interrupt_frame *exception_dispatch(struct interrupt_frame *frame, uint64_t hardware) {
    if (hardware) {
        return hardware_interrupt(frame);
    }
    if ((frame->error_code >> 26 & 0x3F) == CLASS_SYSTEM_CALL && frame_from_program(frame)
        && (frame->error_code & 0xFFFF) == AREOS_CALL_MARK) {
        syscall_dispatch(frame);
        return frame;
    }

    frame->vector = error_number(frame->error_code);
    // The speech thread hit an error: stop speech, keep everything else going.
    if (thread_in_speech()) {
        return thread_speech_crashed();
    }
    // If a program caused it, stop just that program. If the kernel caused
    // it, there's nothing for it but the crash screen.
    if (frame_from_program(frame)) {
        process_crashed(frame);
    }
    kernel_panic_cpu(frame);
}

void frame_print_registers(const struct interrupt_frame *frame) {
    for (int i = 0; i < 31; i++) {
        console_print("x");
        console_print_number((uint64_t)i);
        console_print(i < 10 ? " =" : "=");
        console_print_hex(frame->x[i]);
        console_print(i % 3 == 2 ? "\n  " : "  ");
    }
    console_print("sp =");
    console_print_hex(frame_from_program(frame) ? frame->sp : (uint64_t)(frame + 1));
    console_print("  esr=");
    console_print_hex(frame->error_code);
    console_print("\n  flg=");
    console_print_hex(frame->pstate);
    console_print("\n");
}
