// gic.h - the GIC (Generic Interrupt Controller).
//
// The chip that collects interrupts from hardware and passes them to the
// processor, like the PIC does on a PC. There are two common designs,
// version 2 and version 3; AREOS speaks both.

#ifndef AREOS_GIC_H
#define AREOS_GIC_H

#include <stdint.h>

#define GIC_LINE_TIMER  27     // the processor's own "virtual timer"
#define GIC_LINE_NONE   1020   // this and above mean "nothing really happened"

// Where the chip is. Set by platform_init() before interrupts_init().
struct gic_place {
    int version;                  // 2 or 3
    uint64_t distributor;         // shared by all processors
    uint64_t processor_interface; // version 2 only
    uint64_t redistributor;       // version 3 only
};
extern struct gic_place gic_place;

void gic_init(void);

// Which interrupt is this? Hand the answer to gic_finish when it's dealt with.
uint32_t gic_acknowledge(void);
void gic_finish(uint32_t token);

#endif
