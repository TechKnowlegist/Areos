// virtio_input.h - the keyboard and mouse in a virtual ARM machine.

#ifndef AREOS_VIRTIO_INPUT_H
#define AREOS_VIRTIO_INPUT_H

#include <stdbool.h>

void virtio_input_init(void);

// Collect anything that happened. Called on every clock tick. Returns true
// if a key or the mouse moved.
bool virtio_input_poll(void);

#endif
