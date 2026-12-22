// vectors.S - the first code that runs when an interrupt happens (ARM64).
//
// ARM64 jumps to one of 16 slots in a table, depending on what happened and
// what was running. Each slot saves every register (so the interrupted code
// can carry on afterwards as if nothing happened), calls exception_dispatch()
// in exceptions.c, then restores everything and returns.

.section .text

#define FRAME_SIZE 304

// Save everything. Order must match struct interrupt_frame in arch.h.
.macro SAVE_REGISTERS
    sub     sp, sp, #FRAME_SIZE
    stp     x0, x1, [sp, #0]
    stp     x2, x3, [sp, #16]
    stp     x4, x5, [sp, #32]
    stp     x6, x7, [sp, #48]
    stp     x8, x9, [sp, #64]
    stp     x10, x11, [sp, #80]
    stp     x12, x13, [sp, #96]
    stp     x14, x15, [sp, #112]
    stp     x16, x17, [sp, #128]
    stp     x18, x19, [sp, #144]
    stp     x20, x21, [sp, #160]
    stp     x22, x23, [sp, #176]
    stp     x24, x25, [sp, #192]
    stp     x26, x27, [sp, #208]
    stp     x28, x29, [sp, #224]
    mrs     x9, sp_el0
    stp     x30, x9, [sp, #240]
    mrs     x9, elr_el1
    mrs     x10, spsr_el1
    stp     x9, x10, [sp, #256]
    mrs     x9, esr_el1
    str     x9, [sp, #280]
    mrs     x9, far_el1
    str     x9, [sp, #288]
.endm

// One slot in the table. `kind`: 0 = error or system call, 1 = hardware.
.macro SLOT kind
    .balign 128
    SAVE_REGISTERS
    mov     x1, #\kind
    b       exception_common
.endm

.balign 2048
.global exception_vectors
exception_vectors:
    // While on the level 0 stack in the kernel: never happens in AREOS.
    SLOT 0
    SLOT 1
    SLOT 1
    SLOT 0
    // From the kernel.
    SLOT 0
    SLOT 1
    SLOT 1
    SLOT 0
    // From a program.
    SLOT 0
    SLOT 1
    SLOT 1
    SLOT 0
    // From a 32-bit program: AREOS has none.
    SLOT 0
    SLOT 1
    SLOT 1
    SLOT 0

exception_common:
    mov     x0, sp                  // argument 1: the saved registers
    bl      exception_dispatch
    mov     sp, x0                  // carry on with the frame it hands back: usually
                                    // the same one, or another thread's (see thread.c)
    ldp     x9, x10, [sp, #256]
    msr     elr_el1, x9
    msr     spsr_el1, x10
    ldp     x30, x9, [sp, #240]
    msr     sp_el0, x9
    ldp     x0, x1, [sp, #0]
    ldp     x2, x3, [sp, #16]
    ldp     x4, x5, [sp, #32]
    ldp     x6, x7, [sp, #48]
    ldp     x8, x9, [sp, #64]
    ldp     x10, x11, [sp, #80]
    ldp     x12, x13, [sp, #96]
    ldp     x14, x15, [sp, #112]
    ldp     x16, x17, [sp, #128]
    ldp     x18, x19, [sp, #144]
    ldp     x20, x21, [sp, #160]
    ldp     x22, x23, [sp, #176]
    ldp     x24, x25, [sp, #192]
    ldp     x26, x27, [sp, #208]
    ldp     x28, x29, [sp, #224]
    add     sp, sp, #FRAME_SIZE
    eret                            // return to whatever was interrupted

.section .note.GNU-stack, "", %progbits
