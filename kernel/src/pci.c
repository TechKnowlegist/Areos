// pci.c - finding devices on the PCI bus.
//
// How a device's settings are reached depends on the machine: see
// pci_config.c in each src/arch folder.

#include "pci.h"

bool pci_find(uint16_t vendor, uint16_t device, struct pci_device *out) {
    for (int bus = 0; bus < 256; bus++) {
        for (int slot = 0; slot < 32; slot++) {
            for (int function = 0; function < 8; function++) {
                struct pci_device d = { (uint8_t)bus, (uint8_t)slot, (uint8_t)function };
                uint32_t id = pci_read32(d, 0x00);
                if ((id & 0xFFFF) == 0xFFFF) {
                    if (function == 0) break;   // no device in this slot at all
                    continue;
                }
                if ((id & 0xFFFF) == vendor && (id >> 16) == device) {
                    *out = d;
                    return true;
                }
            }
        }
    }
    return false;
}

uint64_t pci_memory_base(struct pci_device d, int bar) {
    uint8_t offset = (uint8_t)(0x10 + bar * 4);
    uint32_t low = pci_read32(d, offset);
    uint64_t address = low & ~0xFu;
    if ((low & 0x6) == 0x4) {   // a 64-bit address: the next register is its top half
        address |= (uint64_t)pci_read32(d, (uint8_t)(offset + 4)) << 32;
    }
    return address;
}

uint16_t pci_io_base(struct pci_device d, int bar) {
    uint32_t value = pci_read32(d, (uint8_t)(0x10 + bar * 4));
    return (uint16_t)(value & ~3u);   // bit 0 says "I/O ports"; the rest is the address
}

void pci_enable_io_and_dma(struct pci_device d) {
    uint32_t command = pci_read32(d, 0x04);
    command |= (1u << 0) | (1u << 1) | (1u << 2);   // I/O on, memory on, bus mastering on
    pci_write32(d, 0x04, command);
}
