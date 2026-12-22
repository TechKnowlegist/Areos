// usermode.S - jumping into a program (level 0), and coming back.
//
// usermode_enter() saves the kernel's place, then "returns" from a pretend
// interrupt into the program, which is how ARM64 drops to level 0.
// usermode_return() is used when the program exits (or crashes): it jumps
// back to the saved place, so usermode_enter() finally returns.

.section .text

// uint64_t usermode_enter(uint64_t entry, uint64_t user_stack, uint64_t *saved_sp)
// Returns the program's exit code (handed over by usermode_return).
.global usermode_enter
usermode_enter:
    // Save the registers C code expects us to keep.
    stp     x29, x30, [sp, #-96]!
    stp     x19, x20, [sp, #16]
    stp     x21, x22, [sp, #32]
    stp     x23, x24, [sp, #48]
    stp     x25, x26, [sp, #64]
    stp     x27, x28, [sp, #80]
    mov     x3, sp
    str     x3, [x2]

    msr     daifset, #2             // no interrupts while we set this up
    msr     elr_el1, x0             // program start
    msr     sp_el0, x1              // program stack
    msr     spsr_el1, xzr           // level 0, interrupts on

    // Don't leak kernel values to the program.
    .irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30
    mov     x\n, xzr
    .endr
    eret

// void usermode_return(uint64_t saved_sp, uint64_t exit_code)
.global usermode_return
usermode_return:
    mov     sp, x0
    mov     x0, x1
    ldp     x19, x20, [sp, #16]
    ldp     x21, x22, [sp, #32]
    ldp     x23, x24, [sp, #48]
    ldp     x25, x26, [sp, #64]
    ldp     x27, x28, [sp, #80]
    ldp     x29, x30, [sp], #96
    ret

.section .note.GNU-stack, "", %progbits
