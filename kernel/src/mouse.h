// mouse.h - the mouse.
//
// There are two kinds of report. An ordinary mouse only says how far it moved
// since last time ("3 right, 1 up"). In an emulator AREOS can also be told
// exactly where your pointer is, so its pointer sits right under yours.

#ifndef AREOS_MOUSE_H
#define AREOS_MOUSE_H

#include <stdbool.h>
#include <stdint.h>

#define MOUSE_BUTTON_LEFT    0x1
#define MOUSE_BUTTON_RIGHT   0x2
#define MOUSE_BUTTON_MIDDLE  0x4

struct mouse_event {
    int16_t dx;        // movement right (negative = left)
    int16_t dy;        // movement DOWN (negative = up), screen-style
    uint8_t buttons;   // MOUSE_BUTTON_ flags held right now
    bool absolute;     // true: no dx/dy, but x/y say exactly where the pointer is
    int8_t wheel;      // scrolled: positive is down
    uint16_t x, y;     // (absolute only) position on the screen, in pixels
};

// Called by the drivers: something happened.
void mouse_add_event(struct mouse_event event);

// If the mouse moved or a button changed, describe it in *out and return true.
bool mouse_try_get_event(struct mouse_event *out);

#endif
