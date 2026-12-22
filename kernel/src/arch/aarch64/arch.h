// arch.h (ARM64) - the parts of AREOS that depend on the processor.
//
// Every processor family has its own folder under src/arch/ with a file
// called arch.h that offers the same functions. The rest of AREOS only uses
// those, so it doesn't care which processor it is running on.
//
// ARM64 processors have "exception levels" where PCs have rings: programs
// run at level 0 (EL0) and the kernel at level 1 (EL1).

#ifndef AREOS_ARCH_H
#define AREOS_ARCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ARCH_NAME         "ARM64"
#define ARCH_ELF_MACHINE  183      // the number ELF files use for this processor
#define ARCH_STACK_START  0        // new programs start with the stack exactly at the top

// Everything saved when an interrupt or error happens.
// The order here must match vectors.S exactly.
struct interrupt_frame {
    uint64_t x[31];       // the general registers, x0 to x30
    uint64_t sp;          // the program's stack at that moment
    uint64_t pc;          // the instruction that was running
    uint64_t pstate;      // the processor's flags, and which level it was at
    uint64_t vector;      // what happened (AREOS's error numbers)
    uint64_t error_code;  // ARM's own description of it (register ESR)
    uint64_t address;     // the bad address, for page faults (register FAR)
    uint64_t unused;      // keeps the stack lined up to 16 bytes, as ARM insists
};

// Read or write one of the processor's special registers by name.
#define cpu_read_register(name) ({                                   \
    uint64_t value_;                                                 \
    asm volatile ("mrs %0, " #name : "=r"(value_));                  \
    value_; })
#define cpu_write_register(name, value)                              \
    asm volatile ("msr " #name ", %0" : : "r"((uint64_t)(value)))
// Wait until earlier special-register changes have taken effect.
static inline void cpu_settle(void) { asm volatile ("isb" : : : "memory"); }

// Turn on the floating point registers. The kernel itself never uses them,
// but the speech engine and the apps do.
static inline void cpu_enable_floating_point(void) {
    cpu_write_register(cpacr_el1, 3u << 20);
    cpu_settle();
    asm volatile (".arch_extension fp\n msr fpcr, xzr\n msr fpsr, xzr");
}

// 32 registers of 16 bytes each, then the floating point settings.
#define CPU_FLOATING_POINT_SIZE (32 * 16 + 16)

static inline void cpu_save_floating_point(void *area) {
    asm volatile (
        ".arch_extension fp\n .arch_extension simd\n"
        "stp q0, q1, [%0, #0]\n   stp q2, q3, [%0, #32]\n"
        "stp q4, q5, [%0, #64]\n  stp q6, q7, [%0, #96]\n"
        "stp q8, q9, [%0, #128]\n stp q10, q11, [%0, #160]\n"
        "stp q12, q13, [%0, #192]\n stp q14, q15, [%0, #224]\n"
        "stp q16, q17, [%0, #256]\n stp q18, q19, [%0, #288]\n"
        "stp q20, q21, [%0, #320]\n stp q22, q23, [%0, #352]\n"
        "stp q24, q25, [%0, #384]\n stp q26, q27, [%0, #416]\n"
        "stp q28, q29, [%0, #448]\n stp q30, q31, [%0, #480]\n"
        "mrs x9, fpcr\n mrs x10, fpsr\n str x9, [%0, #512]\n str x10, [%0, #520]\n"
        : : "r"(area) : "x9", "x10", "memory");
}

static inline void cpu_restore_floating_point(const void *area) {
    asm volatile (
        ".arch_extension fp\n .arch_extension simd\n"
        "ldp q0, q1, [%0, #0]\n   ldp q2, q3, [%0, #32]\n"
        "ldp q4, q5, [%0, #64]\n  ldp q6, q7, [%0, #96]\n"
        "ldp q8, q9, [%0, #128]\n ldp q10, q11, [%0, #160]\n"
        "ldp q12, q13, [%0, #192]\n ldp q14, q15, [%0, #224]\n"
        "ldp q16, q17, [%0, #256]\n ldp q18, q19, [%0, #288]\n"
        "ldp q20, q21, [%0, #320]\n ldp q22, q23, [%0, #352]\n"
        "ldp q24, q25, [%0, #384]\n ldp q26, q27, [%0, #416]\n"
        "ldp q28, q29, [%0, #448]\n ldp q30, q31, [%0, #480]\n"
        "ldr x9, [%0, #512]\n ldr x10, [%0, #520]\n msr fpcr, x9\n msr fpsr, x10\n"
        : : "r"(area) : "x9", "x10", "memory");
}

// Clean floating point registers for a brand new thread.
static inline void cpu_fresh_floating_point(void *area) {
    uint8_t *bytes = area;
    for (size_t i = 0; i < CPU_FLOATING_POINT_SIZE; i++) bytes[i] = 0;
}

// ---- Interrupts on and off ----

#define PSTATE_IRQ_MASKED (1u << 7)

static inline void interrupts_enable(void)  { asm volatile ("msr daifclr, #2" : : : "memory"); }
static inline void interrupts_disable(void) { asm volatile ("msr daifset, #2" : : : "memory"); }

// Turn interrupts off for a moment, remembering whether they were on.
static inline uint64_t cpu_interrupts_save(void) {
    uint64_t flags = cpu_read_register(daif);
    interrupts_disable();
    return flags;
}
static inline bool cpu_interrupts_were_on(uint64_t flags) {
    return (flags & PSTATE_IRQ_MASKED) == 0;
}
static inline void cpu_interrupts_restore(uint64_t flags) {
    if (cpu_interrupts_were_on(flags)) {
        interrupts_enable();
    }
}

// Rest until the next interrupt.
static inline void cpu_rest(void) { asm volatile ("dsb sy; wfi" : : : "memory"); }

// Interrupts are off: rest, then switch them on. "wfi" wakes up for an
// interrupt even while they're off, so nothing slips in between.
static inline void cpu_enable_interrupts_and_rest(void) {
    cpu_rest();
    interrupts_enable();
}

// ARM processors may reorder reads and writes. Before telling a device "go
// and read this", or after it says "done", make sure memory has caught up.
static inline void cpu_device_barrier(void) { asm volatile ("dsb sy" : : : "memory"); }

// ---- Looking inside a saved interrupt frame ----

static inline uint64_t frame_where(const struct interrupt_frame *f) { return f->pc; }
static inline bool frame_from_program(const struct interrupt_frame *f) { return (f->pstate & 0xF) == 0; }
static inline uint64_t frame_bad_address(const struct interrupt_frame *f) { return f->address; }

// System calls: the number is in x8, details in x0, x1, x2.
static inline uint64_t frame_call_number(const struct interrupt_frame *f) { return f->x[8]; }
static inline uint64_t frame_call_detail(const struct interrupt_frame *f, int which) { return f->x[which]; }
static inline void frame_call_answer(struct interrupt_frame *f, uint64_t answer) { f->x[0] = answer; }

// Build a frame at the top of `stack_top` that "returns" into entry() with
// interrupts on, as if a thread had been stopped before its first instruction.
static inline struct interrupt_frame *frame_for_new_thread(uint64_t stack_top, void (*entry)(void)) {
    struct interrupt_frame *frame = (struct interrupt_frame *)(stack_top - sizeof(*frame));
    uint8_t *bytes = (uint8_t *)frame;
    for (size_t i = 0; i < sizeof(*frame); i++) bytes[i] = 0;
    frame->pc = (uint64_t)entry;
    frame->pstate = 0x5 | (1u << 8) | (1u << 6);   // level 1, own stack; only IRQs on
    return frame;
}

#endif
