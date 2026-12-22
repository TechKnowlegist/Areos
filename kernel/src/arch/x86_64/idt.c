// idt.c - interrupts on x86-64.
//
// The IDT (Interrupt Descriptor Table) is a list the CPU reads to find
// out which code to run for each of the 256 interrupt numbers.
//   0-31   : CPU errors ("exceptions"), like dividing by zero or a bad address
//   32-47  : hardware, like the timer (32) and the keyboard (33)
//   128    : system calls

#include <stdbool.h>
#include <stddef.h>
#include "interrupts.h"
#include "gdt.h"
#include "console.h"
#include "thread.h"
#include "pic.h"
#include "panic.h"
#include "process.h"
#include "syscall.h"

// One entry in the IDT. The CPU dictates this exact layout, which is why
// the handler's address is chopped into three pieces.
struct idt_gate {
    uint16_t address_low;
    uint16_t code_segment;
    uint8_t  ist;              // which emergency stack to use (0 = current)
    uint8_t  flags;            // "present, kernel only, interrupt gate"
    uint16_t address_middle;
    uint32_t address_high;
    uint32_t reserved;
} __attribute__((packed));

// What we hand to the `lidt` instruction: where the table is and its size.
struct idt_pointer {
    uint16_t size;
    uint64_t address;
} __attribute__((packed));

#define IRQ_BASE 32                 // hardware interrupts start at vector 32

#define GATE_INTERRUPT_KERNEL 0x8E  // present | ring 0 | 64-bit interrupt gate
#define GATE_INTERRUPT_USER   0xEE  // same, but programs (ring 3) may trigger it

#define SYSCALL_VECTOR 0x80         // the interrupt programs use to call AREOS

static struct idt_gate idt[256];
static irq_handler irq_handlers[16];

// The 256 stub addresses, from interrupts.S.
extern uint64_t interrupt_stub_table[256];

static uint16_t current_code_segment(void) {
    uint16_t cs;
    asm volatile ("mov %%cs, %0" : "=r"(cs));
    return cs;
}

static void idt_init(void) {
    uint16_t cs = current_code_segment();
    for (int vector = 0; vector < 256; vector++) {
        uint64_t address = interrupt_stub_table[vector];
        idt[vector].address_low    = (uint16_t)(address & 0xFFFF);
        idt[vector].code_segment   = cs;
        idt[vector].ist            = 0;
        idt[vector].flags          = GATE_INTERRUPT_KERNEL;
        idt[vector].address_middle = (uint16_t)((address >> 16) & 0xFFFF);
        idt[vector].address_high   = (uint32_t)(address >> 32);
        idt[vector].reserved       = 0;
    }

    // The system call gate is the one interrupt programs may use on purpose.
    idt[SYSCALL_VECTOR].flags = GATE_INTERRUPT_USER;

    struct idt_pointer pointer = {
        .size = sizeof(idt) - 1,
        .address = (uint64_t)idt,
    };
    asm volatile ("lidt %0" : : "m"(pointer));
}

void irq_set_handler(int irq, irq_handler handler) {
    irq_handlers[irq] = handler;
    pic_unmask(irq);
}

void interrupts_init(void) {
    gdt_init();
    idt_init();
    pic_init();
}

// Called by interrupts.S for every interrupt. Returns the saved registers
// to carry on with (another thread's, if it's time to switch).
struct interrupt_frame *interrupt_dispatch(struct interrupt_frame *frame) {
    if (frame->vector == SYSCALL_VECTOR) {
        syscall_dispatch(frame);
        return frame;
    }

    if (frame->vector < IRQ_BASE) {
        // The speech thread hit an error: stop speech, keep everything else going.
        if (thread_in_speech()) {
            return thread_speech_crashed();
        }
        // A CPU error. If a program caused it, stop just that program.
        // If the kernel caused it, there's nothing for it but the crash screen.
        if (frame_from_program(frame)) {
            process_crashed(frame);
        }
        kernel_panic_cpu(frame);
    }

    if (frame->vector < IRQ_BASE + 16) {
        int irq = (int)(frame->vector - IRQ_BASE);
        if (irq == 7 || irq == 15) {
            // Possibly a "spurious" interrupt: a false alarm from the PIC.
            if (pic_is_spurious(irq)) {
                return frame;
            }
        }
        if (irq_handlers[irq] != NULL) {
            irq_handlers[irq](frame);
        }
        pic_send_end_of_interrupt(irq);
        return thread_schedule(frame, irq);
    }
    return frame;
}

// Print "name=0x0000000000001234" for one register.
static void print_register(const char *name, uint64_t value) {
    console_print(name);
    console_print("=");
    console_print_hex(value);
    console_print("  ");
}

void frame_print_registers(const struct interrupt_frame *frame) {
    print_register("rax", frame->rax); print_register("rbx", frame->rbx);
    print_register("rcx", frame->rcx); console_print("\n  ");
    print_register("rdx", frame->rdx); print_register("rsi", frame->rsi);
    print_register("rdi", frame->rdi); console_print("\n  ");
    print_register("rbp", frame->rbp); print_register("rsp", frame->rsp);
    print_register("r8 ", frame->r8);  console_print("\n  ");
    print_register("r9 ", frame->r9);  print_register("r10", frame->r10);
    print_register("r11", frame->r11); console_print("\n  ");
    print_register("r12", frame->r12); print_register("r13", frame->r13);
    print_register("r14", frame->r14); console_print("\n  ");
    print_register("r15", frame->r15); print_register("err", frame->error_code);
    print_register("flg", frame->rflags);
}
