// platform_arm.h - where things are in an ARM machine.
//
// AREOS on ARM runs on QEMU's "virt" machine. A few addresses are fixed; the
// rest is read from the machine's own description (its ACPI tables).

#ifndef AREOS_PLATFORM_ARM_H
#define AREOS_PLATFORM_ARM_H

#include <stdint.h>

#define PLATFORM_SERIAL    0x09000000
#define PLATFORM_CLOCK     0x09010000
#define PLATFORM_IO_PORTS  0x3EFF0000   // PCI devices' "I/O ports", as memory (64 KB)

extern uint64_t platform_pci_settings;  // where PCI configuration space starts
extern uint8_t platform_pci_last_bus;   // how many buses it covers

#endif
