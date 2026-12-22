// mmio.h - talking to hardware through memory ("memory-mapped I/O").
//
// Many devices show their registers as if they were memory. Each read or
// write must reach the device exactly once, at exactly the right size, and
// in order. The ARM versions are spelled out in assembly because, when AREOS
// runs directly on a real ARM processor inside a virtual machine, QEMU can
// only recognise the plainest load and store instructions.

#ifndef AREOS_MMIO_H
#define AREOS_MMIO_H

#include <stdint.h>
#include "arch.h"

#if defined(__aarch64__)
#define MMIO_READ(bits, type, instruction, reg)                                   \
    static inline type mmio_read##bits(const volatile void *address) {            \
        type value;                                                               \
        asm volatile (instruction " %" reg "0, [%1]" : "=r"(value) : "r"(address)); \
        asm volatile ("dsb ld" : : : "memory");                                   \
        return value;                                                             \
    }
#define MMIO_WRITE(bits, type, instruction, reg)                                  \
    static inline void mmio_write##bits(volatile void *address, type value) {     \
        asm volatile ("dsb st" : : : "memory");                                   \
        asm volatile (instruction " %" reg "0, [%1]" : : "rZ"(value), "r"(address) : "memory"); \
    }
MMIO_READ(8, uint8_t, "ldrb", "w")
MMIO_READ(16, uint16_t, "ldrh", "w")
MMIO_READ(32, uint32_t, "ldr", "w")
MMIO_READ(64, uint64_t, "ldr", "x")
MMIO_WRITE(8, uint8_t, "strb", "w")
MMIO_WRITE(16, uint16_t, "strh", "w")
MMIO_WRITE(32, uint32_t, "str", "w")
MMIO_WRITE(64, uint64_t, "str", "x")
#else
#define MMIO_PLAIN(bits, type)                                                    \
    static inline type mmio_read##bits(const volatile void *address) {            \
        return *(const volatile type *)address;                                   \
    }                                                                             \
    static inline void mmio_write##bits(volatile void *address, type value) {     \
        cpu_device_barrier();                                                     \
        *(volatile type *)address = value;                                        \
    }
MMIO_PLAIN(8, uint8_t)
MMIO_PLAIN(16, uint16_t)
MMIO_PLAIN(32, uint32_t)
MMIO_PLAIN(64, uint64_t)
#endif

#endif
