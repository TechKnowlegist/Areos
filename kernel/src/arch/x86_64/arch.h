// arch.h (x86-64) - the parts of AREOS that depend on the processor.
//
// Every processor family has its own folder under src/arch/ with a file
// called arch.h that offers the same functions. The rest of AREOS only uses
// those, so it doesn't care which processor it is running on.

#ifndef AREOS_ARCH_H
#define AREOS_ARCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ARCH_NAME         "x86-64"
#define ARCH_ELF_MACHINE  62       // the number ELF files use for this processor
// Where a new program's stack pointer starts, measured down from the top:
// C functions expect the stack to look the way it does right after "call".
#define ARCH_STACK_START  8

// Everything the CPU and our stub saved when the interrupt happened.
// The order here must match interrupts.S exactly.
struct interrupt_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector;      // which interrupt this is
    uint64_t error_code;  // extra info for some CPU errors (0 otherwise)
    uint64_t rip;         // the instruction that was running
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;         // the stack at that moment
    uint64_t ss;
};

// MSRs ("model-specific registers") are special CPU settings.
static inline uint64_t cpu_read_msr(uint32_t msr) {
    uint32_t low, high;
    asm volatile ("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return ((uint64_t)high << 32) | low;
}

static inline void cpu_write_msr(uint32_t msr, uint64_t value) {
    asm volatile ("wrmsr" : : "c"(msr), "a"((uint32_t)value), "d"((uint32_t)(value >> 32)));
}

// Turn on SSE, the CPU's floating point unit for decimals. The kernel
// itself never uses it, but the speech engine (and some apps) need it.
static inline void cpu_enable_floating_point(void) {
    uint64_t cr0, cr4;
    asm volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 &= ~(1ull << 2);   // EM off: no x87 emulation
    cr0 |= (1ull << 1);    // MP on
    asm volatile ("mov %0, %%cr0" : : "r"(cr0));
    asm volatile ("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= (1ull << 9) | (1ull << 10);   // OSFXSR + OSXMMEXCPT: SSE allowed
    asm volatile ("mov %0, %%cr4" : : "r"(cr4));
    uint32_t mxcsr = 0x1F80;             // all floating point errors quietly ignored
    asm volatile ("fninit; ldmxcsr %0" : : "m"(mxcsr));
}

// Save / restore every floating point register (512 bytes, 16-byte aligned).
static inline void cpu_save_floating_point(void *area) {
    asm volatile ("fxsave64 (%0)" : : "r"(area) : "memory");
}
static inline void cpu_restore_floating_point(const void *area) {
    asm volatile ("fxrstor64 (%0)" : : "r"(area) : "memory");
}

// Turn interrupts off for a moment, remembering whether they were on.
static inline uint64_t cpu_interrupts_save(void) {
    uint64_t flags;
    asm volatile ("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
    return flags;
}
static inline void cpu_interrupts_restore(uint64_t flags) {
    if (flags & (1 << 9)) {
        asm volatile ("sti" : : : "memory");
    }
}

// Were interrupts on when cpu_interrupts_save was called?
static inline bool cpu_interrupts_were_on(uint64_t flags) {
    return (flags & (1 << 9)) != 0;
}

// Turn interrupts on/off for the whole CPU.
static inline void interrupts_enable(void)  { asm volatile ("sti" : : : "memory"); }
static inline void interrupts_disable(void) { asm volatile ("cli" : : : "memory"); }

// Rest until the next interrupt.
static inline void cpu_rest(void) { asm volatile ("hlt"); }

// Interrupts are off: switch them on and rest, without missing one that
// arrives in between ("sti" waits one instruction, so nothing slips in).
static inline void cpu_enable_interrupts_and_rest(void) { asm volatile ("sti; hlt"); }

// Make sure memory written so far is visible to devices before carrying on.
// x86 always keeps its writes in order, so only the compiler needs telling.
static inline void cpu_device_barrier(void) { asm volatile ("" : : : "memory"); }

#define CPU_FLOATING_POINT_SIZE 512
// Save clean floating point registers into `area`, for a brand new thread.
static inline void cpu_fresh_floating_point(void *area) {
    uint32_t mxcsr = 0x1F80;
    asm volatile ("fninit; ldmxcsr %0" : : "m"(mxcsr));
    cpu_save_floating_point(area);
}

// ---- Looking inside a saved interrupt frame ----

static inline uint64_t frame_where(const struct interrupt_frame *f) { return f->rip; }
static inline bool frame_from_program(const struct interrupt_frame *f) { return (f->cs & 3) == 3; }

// The address behind a page fault (the CPU keeps it in register CR2).
static inline uint64_t frame_bad_address(const struct interrupt_frame *f) {
    (void)f;
    uint64_t address;
    asm volatile ("mov %%cr2, %0" : "=r"(address));
    return address;
}

// System calls: the number is in rax, details in rdi, rsi, rdx.
static inline uint64_t frame_call_number(const struct interrupt_frame *f) { return f->rax; }
static inline uint64_t frame_call_detail(const struct interrupt_frame *f, int which) {
    return which == 0 ? f->rdi : which == 1 ? f->rsi : f->rdx;
}
static inline void frame_call_answer(struct interrupt_frame *f, uint64_t answer) { f->rax = answer; }

// Build a frame at the top of `stack_top` that "returns" into entry() with
// interrupts on, as if a thread had been stopped before its first instruction.
static inline struct interrupt_frame *frame_for_new_thread(uint64_t stack_top, void (*entry)(void)) {
    struct interrupt_frame *frame = (struct interrupt_frame *)(stack_top - 8 - sizeof(*frame));
    uint8_t *bytes = (uint8_t *)frame;
    for (size_t i = 0; i < sizeof(*frame); i++) bytes[i] = 0;
    uint16_t cs, ss;
    asm volatile ("mov %%cs, %0" : "=r"(cs));
    asm volatile ("mov %%ss, %0" : "=r"(ss));
    frame->rip = (uint64_t)entry;
    frame->cs = cs;
    frame->rflags = 0x202;          // interrupts on
    frame->rsp = stack_top - 8;     // as if entry() had just been called
    frame->ss = ss;
    return frame;
}

#endif
