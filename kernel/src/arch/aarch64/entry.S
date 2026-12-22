// entry.S - the very first AREOS instructions on ARM64.
//
// The bootloader starts us on the "level 0 stack". Interrupts would then
// arrive on a different, empty stack, so first move over to the kernel's own
// stack register. Also say where the interrupt code is, so an early crash
// gives a crash screen and not silence.

.section .text

.global arch_entry
.type arch_entry, @function
arch_entry:
    mov     x0, sp
    msr     spsel, #1
    mov     sp, x0
    adrp    x0, exception_vectors
    add     x0, x0, :lo12:exception_vectors
    msr     vbar_el1, x0
    isb
    mov     x29, xzr
    mov     x30, xzr
    b       kmain

.section .note.GNU-stack, "", %progbits
