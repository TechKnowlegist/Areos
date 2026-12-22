// pci_config.c - reading PCI settings on a PC.
//
// PCI "configuration space" is reached through two I/O ports: write which
// device and register you want to 0xCF8, then read or write 0xCFC.

#include "pci.h"
#include "io.h"

#define CONFIG_ADDRESS 0xCF8
#define CONFIG_DATA    0xCFC

static uint32_t address_of(struct pci_device d, uint8_t offset) {
    return (1u << 31) | ((uint32_t)d.bus << 16) | ((uint32_t)d.slot << 11)
         | ((uint32_t)d.function << 8) | (offset & 0xFC);
}

uint32_t pci_read32(struct pci_device d, uint8_t offset) {
    outl(CONFIG_ADDRESS, address_of(d, offset));
    return inl(CONFIG_DATA);
}

void pci_write32(struct pci_device d, uint8_t offset, uint32_t value) {
    outl(CONFIG_ADDRESS, address_of(d, offset));
    outl(CONFIG_DATA, value);
}
