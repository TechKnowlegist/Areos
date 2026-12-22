// mouse.c - mouse events, waiting to be collected.
//
// The drivers (PS/2 on PCs, virtio on ARM: see src/arch) add events here as
// they happen, and programs take them from the front.

#include "mouse.h"

#define QUEUE_SIZE 64
static struct mouse_event queue[QUEUE_SIZE];
static volatile uint32_t queue_head = 0;
static volatile uint32_t queue_tail = 0;

void mouse_add_event(struct mouse_event event) {
    uint32_t next = (queue_tail + 1) % QUEUE_SIZE;
    if (next == queue_head) {
        return;  // queue full: drop it
    }
    queue[queue_tail] = event;
    queue_tail = next;
}

bool mouse_try_get_event(struct mouse_event *out) {
    if (queue_head == queue_tail) {
        return false;
    }
    *out = queue[queue_head];
    queue_head = (queue_head + 1) % QUEUE_SIZE;
    return true;
}
