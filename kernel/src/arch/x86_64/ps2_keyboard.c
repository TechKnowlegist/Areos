// ps2_keyboard.c - the PS/2 keyboard driver, for PCs.
//
// Each key press triggers an interrupt: the keyboard taps AREOS on the
// shoulder, and we pick up the scancode and pass it to keyboard.c.

#include "ps2.h"
#include "io.h"
#include "interrupts.h"
#include "keyboard.h"

#define KEYBOARD_DATA_PORT    0x60  // where scancodes arrive
#define KEYBOARD_STATUS_PORT  0x64  // tells us if a scancode is waiting
#define STATUS_OUTPUT_FULL    0x01  // bit set = there's a byte to read

// Runs every time a key goes down or up (hardware interrupt 1).
static void on_keyboard_interrupt(struct interrupt_frame *frame) {
    (void)frame;
    keyboard_add_scancode(inb(KEYBOARD_DATA_PORT));
}

void ps2_keyboard_init(void) {
    // Throw away anything left over from before AREOS started.
    while (inb(KEYBOARD_STATUS_PORT) & STATUS_OUTPUT_FULL) {
        inb(KEYBOARD_DATA_PORT);
    }
    irq_set_handler(IRQ_KEYBOARD, on_keyboard_interrupt);
}
