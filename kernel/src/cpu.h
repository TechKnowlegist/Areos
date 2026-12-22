// cpu.h - things that control the processor itself.
//
// Most of it differs between processors, so it lives in arch.h: one version
// in src/arch/x86_64/ (PCs) and one in src/arch/aarch64/ (ARM).

#ifndef AREOS_CPU_H
#define AREOS_CPU_H

#include "arch.h"

// Stop the processor for good. Nothing runs after this.
__attribute__((noreturn))
static inline void cpu_halt_forever(void) {
    for (;;) {
        interrupts_disable();
        cpu_rest();
    }
}

#endif
