// virtio_input.c - the keyboard and mouse in a virtual ARM machine.
//
// Each device sends small events: "key 30 went down", "x is now 12000".
// Key numbers are Linux's, which (handily) match PC scancodes for the main
// part of the keyboard.

#include <stddef.h>
#include "virtio_input.h"
#include "virtio.h"
#include "graphics.h"
#include "keyboard.h"
#include "mouse.h"
#include "pmm.h"

#define VIRTIO_VENDOR 0x1AF4
#define VIRTIO_INPUT  0x1052

struct input_event {
    uint16_t type;
    uint16_t code;
    uint32_t value;
};

#define TYPE_END       0      // "that's everything for now"
#define TYPE_KEY       1
#define TYPE_MOVE      2      // moved by
#define TYPE_POSITION  3      // moved to
#define CODE_X         0
#define CODE_Y         1
#define CODE_WHEEL     8      // positive is up
#define POSITION_RANGE 0x7FFF
#define BUTTON_FIRST   0x110  // left, right, middle

#define DEVICES_MAX 4
static struct {
    struct virtio_device device;
    struct virtio_queue queue;
    struct input_event *events;
} inputs[DEVICES_MAX];
static int input_count = 0;

// The keys whose Linux number isn't the PC scancode. Those have an 0xE0
// scancode in front on a PC.
static uint8_t extended_scancode(uint16_t key) {
    switch (key) {
    case 96:  return 0x1C;   // keypad Enter
    case 97:  return 0x1D;   // right Ctrl
    case 98:  return 0x35;   // keypad /
    case 100: return 0x38;   // right Alt
    case 102: return 0x47;   // Home
    case 103: return 0x48;   // Up
    case 104: return 0x49;   // Page Up
    case 105: return 0x4B;   // Left
    case 106: return 0x4D;   // Right
    case 107: return 0x4F;   // End
    case 108: return 0x50;   // Down
    case 109: return 0x51;   // Page Down
    case 110: return 0x52;   // Insert
    case 111: return 0x53;   // Delete
    case 125: return 0x5B;   // left Windows key
    case 126: return 0x5C;   // right Windows key
    default:  return 0;
    }
}

static struct mouse_event pending;    // built up until TYPE_END
static bool mouse_changed = false;
static uint32_t position_x = 0, position_y = 0;

static void on_key(uint16_t key, bool pressed) {
    if (key >= BUTTON_FIRST && key < BUTTON_FIRST + 3) {
        uint8_t bit = (uint8_t)(1u << (key - BUTTON_FIRST));   // same order as MOUSE_BUTTON_
        if (pressed) pending.buttons |= bit;
        else pending.buttons &= (uint8_t)~bit;
        mouse_changed = true;
        return;
    }
    uint8_t released = pressed ? 0 : 0x80;
    uint8_t extended = extended_scancode(key);
    if (extended != 0) {
        keyboard_add_scancode(0xE0);
        keyboard_add_scancode(extended | released);
    } else if (key > 0 && key < 0x59) {
        keyboard_add_scancode((uint8_t)key | released);
    }
}

static void on_event(const struct input_event *event) {
    switch (event->type) {
    case TYPE_KEY:
        on_key(event->code, event->value != 0);   // 2 means "still held, repeating"
        break;
    case TYPE_MOVE:
        if (event->code == CODE_X) pending.dx = (int16_t)(pending.dx + (int32_t)event->value);
        else if (event->code == CODE_Y) pending.dy = (int16_t)(pending.dy + (int32_t)event->value);
        else if (event->code == CODE_WHEEL) pending.wheel = (int8_t)(pending.wheel - (int32_t)event->value);
        else break;
        mouse_changed = true;
        break;
    case TYPE_POSITION:
        if (event->code == CODE_X) position_x = event->value;
        else if (event->code == CODE_Y) position_y = event->value;
        else break;
        pending.absolute = true;
        mouse_changed = true;
        break;
    case TYPE_END:
        if (mouse_changed) {
            pending.x = (uint16_t)((uint64_t)position_x * graphics_screen_width() / (POSITION_RANGE + 1));
            pending.y = (uint16_t)((uint64_t)position_y * graphics_screen_height() / (POSITION_RANGE + 1));
            if (position_x != 0 || position_y != 0) pending.absolute = true;   // a scroll happens where the pointer is
            mouse_add_event(pending);
            pending.dx = pending.dy = 0;
            pending.wheel = 0;
            mouse_changed = false;
        }
        break;
    }
}

bool virtio_input_poll(void) {
    bool any = false;
    for (int i = 0; i < input_count; i++) {
        struct virtio_queue *queue = &inputs[i].queue;
        uint16_t slot;
        uint32_t length;
        bool gave_back = false;
        while (virtio_take(queue, &slot, &length)) {
            if (slot < queue->size) {
                on_event(&inputs[i].events[slot]);
                virtio_offer(queue, slot);   // it can use this one again
            }
            gave_back = true;
        }
        if (gave_back) {
            virtio_ring(queue);
            any = true;
        }
    }
    return any;
}

void virtio_input_init(void) {
    for (uint8_t slot = 0; slot < 32 && input_count < DEVICES_MAX; slot++) {
        struct pci_device card = { 0, slot, 0 };
        if (pci_read32(card, 0) != ((uint32_t)VIRTIO_INPUT << 16 | VIRTIO_VENDOR)) continue;
        struct virtio_device *device = &inputs[input_count].device;
        struct virtio_queue *queue = &inputs[input_count].queue;
        struct input_event *events = pmm_alloc_pages(1);
        if (events == NULL || !virtio_start(card, device, 0) || !virtio_queue_start(device, 0, queue)) continue;
        inputs[input_count].events = events;
        for (uint16_t i = 0; i < queue->size; i++) {
            queue->descriptors[i].address = pmm_physical_address(&events[i]);
            queue->descriptors[i].length = sizeof(struct input_event);
            queue->descriptors[i].flags = VIRTIO_DEVICE_WRITES;
            virtio_offer(queue, i);
        }
        virtio_ready(device);
        virtio_ring(queue);
        input_count++;
    }
}
