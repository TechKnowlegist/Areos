// serial.c - the serial port on ARM (a "PL011" chip).
//
// It's reached through memory, which AREOS can't do until its memory manager
// is running. Anything printed before that waits in a small buffer.

#include <stddef.h>
#include "serial.h"
#include "mmio.h"
#include "platform_arm.h"
#include "vmm.h"

#define REG_DATA    0x00
#define REG_FLAGS   0x18
#define REG_LINE    0x2C
#define REG_CONTROL 0x30

#define FLAG_NOTHING_ARRIVED (1u << 4)
#define FLAG_FULL            (1u << 5)

static volatile uint8_t *port = NULL;
static char early[4096];
static uint32_t early_count = 0;

void serial_init(void) {
    // Nothing yet: see serial_connect.
}

void serial_connect(void) {
    port = vmm_map_hardware(PLATFORM_SERIAL);
    mmio_write32(port + REG_CONTROL, 0);
    mmio_write32(port + REG_LINE, (3u << 5) | (1u << 4));        // 8 bits, buffers on
    mmio_write32(port + REG_CONTROL, (1u << 0) | (1u << 8) | (1u << 9));  // on, send, receive
    for (uint32_t i = 0; i < early_count; i++) {
        serial_putc(early[i]);
    }
}

void serial_putc(char c) {
    if (port == NULL) {
        if (early_count < sizeof(early)) early[early_count++] = c;
        return;
    }
    while (mmio_read32(port + REG_FLAGS) & FLAG_FULL) {
        // wait for room
    }
    mmio_write32(port + REG_DATA, (uint8_t)c);
}

bool serial_try_getc(char *out) {
    if (port == NULL || (mmio_read32(port + REG_FLAGS) & FLAG_NOTHING_ARRIVED)) {
        return false;
    }
    *out = (char)mmio_read32(port + REG_DATA);
    return true;
}
