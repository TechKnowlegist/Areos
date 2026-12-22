// platform.c - the odds and ends of an ARM machine.
//
// The machine describes itself in "ACPI tables", left in memory by the
// firmware. We read just four of them: XSDT (the list of tables), MADT (the
// interrupt controller), MCFG (PCI) and FADT (how to switch off).

#include <limine.h>
#include <stddef.h>
#include "platform.h"
#include "platform_arm.h"
#include "gic.h"
#include "screen.h"
#include "io.h"
#include "memory.h"
#include "pmm.h"
#include "virtio_input.h"
#include "vmm.h"

__attribute__((used, section(".limine_requests")))
static volatile struct limine_rsdp_request rsdp_request = {
    .id = LIMINE_RSDP_REQUEST_ID,
    .revision = 0
};

uint64_t platform_pci_settings = 0x4010000000;   // QEMU's usual place
uint8_t platform_pci_last_bus = 255;
volatile uint8_t *io_ports;
static bool power_through_hvc = true;

// Tables aren't lined up nicely, so copy numbers out byte by byte.
static uint64_t number_at(const uint8_t *p, int bytes) {
    uint64_t value = 0;
    for (int i = bytes - 1; i >= 0; i--) value = value << 8 | p[i];
    return value;
}

static bool is_table(const uint8_t *table, const char *name) {
    for (int i = 0; i < 4; i++) {
        if (table[i] != (uint8_t)name[i]) return false;
    }
    return true;
}

// MADT: a list of entries, each starting with its type and length.
static void read_interrupt_controller(const uint8_t *madt) {
    const uint8_t *end = madt + number_at(madt + 4, 4);
    for (const uint8_t *p = madt + 44; p + 2 <= end && p[1] != 0; p += p[1]) {
        if (p[0] == 0x0B) {                       // a processor
            uint64_t interface = number_at(p + 32, 8), redistributor = number_at(p + 60, 8);
            if (interface != 0) gic_place.processor_interface = interface;
            if (redistributor != 0) gic_place.redistributor = redistributor;
        } else if (p[0] == 0x0C) {                // the distributor
            gic_place.distributor = number_at(p + 8, 8);
            if (p[20] != 0) gic_place.version = p[20];
        } else if (p[0] == 0x0E) {                // the redistributors
            gic_place.redistributor = number_at(p + 4, 8);
        }
    }
}

void platform_init(void) {
    if (rsdp_request.response != NULL) {
        const uint8_t *rsdp = rsdp_request.response->address;
        const uint8_t *list = pmm_pointer(number_at(rsdp + 24, 8));
        uint64_t count = (number_at(list + 4, 4) - 36) / 8;
        for (uint64_t i = 0; i < count; i++) {
            const uint8_t *table = pmm_pointer(number_at(list + 36 + i * 8, 8));
            if (is_table(table, "APIC")) {
                read_interrupt_controller(table);
            } else if (is_table(table, "MCFG")) {
                platform_pci_settings = number_at(table + 44, 8);
                platform_pci_last_bus = table[44 + 11];
            } else if (is_table(table, "FACP")) {
                power_through_hvc = (table[129] & 2) != 0;
            }
        }
    }
    for (uint64_t page = 0; page < 0x10000; page += PAGE_SIZE) {
        volatile void *mapped = vmm_map_hardware(PLATFORM_IO_PORTS + page);
        if (page == 0) io_ports = mapped;
    }
}

void platform_screen_init(struct limine_framebuffer *screen) {
    vmm_map_screen_as_memory(screen->address, screen->pitch * screen->height);
    screen_choose_size(screen, 1280, 800);
}

void platform_input_init(void) {
    virtio_input_init();
}

// ---- Power ----
//
// ARM machines have a small standard called PSCI: put a number in x0 and ask
// whoever is above us (the emulator) to do it.

#define PSCI_OFF     0x84000008
#define PSCI_RESTART 0x84000009

static void power_call(uint64_t what) {
    register uint64_t x0 asm ("x0") = what;
    if (power_through_hvc) {
        asm volatile ("hvc #0" : "+r"(x0) : : "x1", "x2", "x3", "memory");
    } else {
        asm volatile ("smc #0" : "+r"(x0) : : "x1", "x2", "x3", "memory");
    }
}

void platform_power_off(void) { power_call(PSCI_OFF); }
void platform_restart(void)   { power_call(PSCI_RESTART); }
