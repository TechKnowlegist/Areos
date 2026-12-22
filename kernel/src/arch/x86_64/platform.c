// platform.c - the odds and ends of a PC.

#include "platform.h"
#include "ps2.h"
#include "io.h"

void platform_init(void) {
    // Everything a PC has sits at well-known I/O ports: nothing to look up.
}

void platform_screen_init(struct limine_framebuffer *screen) {
    (void)screen;   // the bootloader already picked a good size
}

void platform_input_init(void) {
    ps2_keyboard_init();
    ps2_mouse_init();
}

void platform_power_off(void) {
    // QEMU's virtual power button. Real hardware needs ACPI (much later).
    outw(0x604, 0x2000);
}

void platform_restart(void) {
    // Ask the keyboard controller to pulse the CPU's reset line.
    // (Odd but true: this is the classic way PCs reboot.)
    outb(0x64, 0xFE);
}
