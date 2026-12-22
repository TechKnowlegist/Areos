// virtio.h - devices made for virtual machines.
//
// Real hardware is full of history. "virtio" devices exist only inside
// virtual machines, so they are simple and fast: we and the device share a
// "queue" in memory. We leave buffers in it, the device uses them and says so.

#ifndef AREOS_VIRTIO_H
#define AREOS_VIRTIO_H

#include <stdbool.h>
#include <stdint.h>
#include "pci.h"

#define VIRTIO_QUEUE_MAX 64

struct virtio_descriptor {
    uint64_t address;
    uint32_t length;
    uint16_t flags;      // VIRTIO_ below
    uint16_t next;
};
#define VIRTIO_MORE           1   // carries on in descriptor `next`
#define VIRTIO_DEVICE_WRITES  2   // the device fills this one in

struct virtio_queue {
    uint16_t size;
    uint16_t number;
    struct virtio_descriptor *descriptors;
    volatile uint16_t *offered;           // flags, index, then descriptor numbers
    volatile uint8_t *used;               // flags, index, then { number, length } pairs
    uint16_t offered_index, used_seen;
    volatile uint8_t *doorbell;
};

struct virtio_device {
    volatile uint8_t *common;             // the settings every virtio device has
    volatile uint8_t *notify;
    volatile uint8_t *settings;           // the ones for this kind of device
    uint32_t notify_step;
};

// Wake a device up. `features` are the extras we want (first 32 only).
bool virtio_start(struct pci_device card, struct virtio_device *device, uint32_t features);
bool virtio_queue_start(struct virtio_device *device, uint16_t number, struct virtio_queue *queue);
void virtio_ready(struct virtio_device *device);   // all queues set up: go

// Offer the chain of descriptors starting at `first`, then ring the bell.
void virtio_offer(struct virtio_queue *queue, uint16_t first);
void virtio_ring(struct virtio_queue *queue);
// Has the device finished with one? Says which, and how much it wrote.
bool virtio_take(struct virtio_queue *queue, uint16_t *first, uint32_t *length);

#endif
