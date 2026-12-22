// gic.c - the GIC (Generic Interrupt Controller), versions 2 and 3.

#include "gic.h"
#include "mmio.h"
#include "vmm.h"
#include "pmm.h"

struct gic_place gic_place = {
    // QEMU's "virt" machine, in case the machine doesn't describe itself.
    .version = 2,
    .distributor = 0x08000000,
    .processor_interface = 0x08010000,
    .redistributor = 0x080A0000,
};

// Distributor registers.
#define D_CONTROL        0x000
#define D_GROUP          0x080
#define D_ENABLE         0x100
#define D_PRIORITY       0x400
// Version 2 processor interface registers.
#define C_CONTROL        0x00
#define C_PRIORITY_MASK  0x04
#define C_ACKNOWLEDGE    0x0C
#define C_FINISH         0x10
// Version 3 redistributor registers. The second 64 KB repeats the
// distributor's layout for this processor's private interrupts.
#define R_WAKER          0x0014
#define R_PRIVATE        0x10000

static volatile uint8_t *distributor, *interface, *redistributor;

static volatile uint8_t *map(uint64_t physical, uint64_t size) {
    volatile uint8_t *start = NULL;
    for (uint64_t offset = 0; offset < size; offset += PAGE_SIZE) {
        volatile void *page = vmm_map_hardware(physical + offset);
        if (offset == 0) start = page;
    }
    return start;
}

static void init_v2(void) {
    interface = map(gic_place.processor_interface, 0x2000);
    mmio_write32(distributor + D_CONTROL, 0);
    mmio_write8(distributor + D_PRIORITY + GIC_LINE_TIMER, 0x80);
    mmio_write32(distributor + D_ENABLE, 1u << GIC_LINE_TIMER);
    mmio_write32(distributor + D_CONTROL, 1);
    mmio_write32(interface + C_PRIORITY_MASK, 0xF0);   // let everything through
    mmio_write32(interface + C_CONTROL, 1);
}

static void init_v3(void) {
    redistributor = map(gic_place.redistributor, 0x20000);
    mmio_write32(distributor + D_CONTROL, (1u << 4) | (1u << 1));   // version 3 style, group 1 on

    // Wake up this processor's part.
    mmio_write32(redistributor + R_WAKER, mmio_read32(redistributor + R_WAKER) & ~(1u << 1));
    for (int tries = 0; tries < 1000000 && (mmio_read32(redistributor + R_WAKER) & (1u << 2)); tries++) { }

    volatile uint8_t *private = redistributor + R_PRIVATE;
    mmio_write32(private + D_GROUP, 0xFFFFFFFF);
    mmio_write8(private + D_PRIORITY + GIC_LINE_TIMER, 0x80);
    mmio_write32(private + D_ENABLE, 1u << GIC_LINE_TIMER);

    // The processor's side is reached through special registers.
    cpu_write_register(S3_0_C12_C12_5, cpu_read_register(S3_0_C12_C12_5) | 1);  // ICC_SRE_EL1
    cpu_settle();
    cpu_write_register(S3_0_C4_C6_0, 0xF0);     // ICC_PMR_EL1: let everything through
    cpu_write_register(S3_0_C12_C12_3, 0);      // ICC_BPR1_EL1
    cpu_write_register(S3_0_C12_C12_4, 0);      // ICC_CTLR_EL1
    cpu_write_register(S3_0_C12_C12_7, 1);      // ICC_IGRPEN1_EL1: group 1 on
    cpu_settle();
}

void gic_init(void) {
    distributor = map(gic_place.distributor, 0x10000);
    if (gic_place.version >= 3) {
        init_v3();
    } else {
        init_v2();
    }
}

uint32_t gic_acknowledge(void) {
    if (gic_place.version >= 3) {
        uint32_t token = (uint32_t)cpu_read_register(S3_0_C12_C12_0);  // ICC_IAR1_EL1
        cpu_device_barrier();
        return token;
    }
    return mmio_read32(interface + C_ACKNOWLEDGE);
}

void gic_finish(uint32_t token) {
    if (gic_place.version >= 3) {
        cpu_write_register(S3_0_C12_C12_1, token);  // ICC_EOIR1_EL1
        cpu_settle();
    } else {
        mmio_write32(interface + C_FINISH, token);
    }
}
