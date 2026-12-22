// io.h - I/O ports, on ARM.
//
// ARM processors have no I/O ports. Some PCI cards (like our sound card)
// still use them, so ARM machines set aside a window of memory where each
// address stands for one port.

#ifndef AREOS_IO_H
#define AREOS_IO_H

#include "mmio.h"

extern volatile uint8_t *io_ports;   // set up by platform_init()

static inline uint8_t  inb(uint16_t port) { return mmio_read8(io_ports + port); }
static inline uint16_t inw(uint16_t port) { return mmio_read16(io_ports + port); }
static inline uint32_t inl(uint16_t port) { return mmio_read32(io_ports + port); }
static inline void outb(uint16_t port, uint8_t value)  { mmio_write8(io_ports + port, value); }
static inline void outw(uint16_t port, uint16_t value) { mmio_write16(io_ports + port, value); }
static inline void outl(uint16_t port, uint32_t value) { mmio_write32(io_ports + port, value); }

#endif
