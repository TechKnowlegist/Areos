// pci_config.c - reading PCI settings on ARM.
//
// Every device's settings simply appear in memory: 4 KB per device, one
// after another, in order of bus, slot and function.

#include "pci.h"
#include "mmio.h"
#include "platform_arm.h"
#include "vmm.h"

static volatile uint8_t *settings_of(struct pci_device d) {
    // Mapping the same page again and again is slow: remember the last few.
    static struct { uint64_t physical; volatile uint8_t *mapped; } recent[16];
    uint64_t physical = platform_pci_settings
                      + ((uint64_t)d.bus << 20 | (uint64_t)d.slot << 15 | (uint64_t)d.function << 12);
    int which = (d.slot ^ d.function ^ d.bus) & 15;
    if (recent[which].physical != physical) {
        recent[which].mapped = vmm_map_hardware(physical);
        recent[which].physical = physical;
    }
    return recent[which].mapped;
}

uint32_t pci_read32(struct pci_device d, uint8_t offset) {
    if (d.bus > platform_pci_last_bus) return 0xFFFFFFFF;   // nobody there
    return mmio_read32(settings_of(d) + (offset & 0xFC));
}

void pci_write32(struct pci_device d, uint8_t offset, uint32_t value) {
    mmio_write32(settings_of(d) + (offset & 0xFC), value);
}
