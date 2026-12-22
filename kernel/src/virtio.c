// virtio.c - the part every virtio device has in common.

#include <stddef.h>
#include "virtio.h"
#include "memory.h"
#include "mmio.h"
#include "pmm.h"
#include "vmm.h"

// The common settings block.
#define DEVICE_FEATURE_SELECT 0x00
#define DEVICE_FEATURE        0x04
#define DRIVER_FEATURE_SELECT 0x08
#define DRIVER_FEATURE        0x0C
#define STATUS                0x14
#define QUEUE_SELECT          0x16
#define QUEUE_SIZE            0x18
#define QUEUE_VECTOR          0x1A
#define QUEUE_ENABLE          0x1C
#define QUEUE_NOTIFY_OFFSET   0x1E
#define QUEUE_DESCRIPTORS     0x20
#define QUEUE_OFFERED         0x28
#define QUEUE_USED            0x30

#define STATUS_SEEN     1
#define STATUS_DRIVER   2
#define STATUS_GO       4
#define STATUS_FEATURES 8

#define KIND_COMMON  1
#define KIND_NOTIFY  2
#define KIND_DEVICE  4

static uint8_t read_config8(struct pci_device d, uint8_t offset) {
    return (uint8_t)(pci_read32(d, offset) >> ((offset & 3) * 8));
}

static volatile uint8_t *map_block(struct pci_device card, int bar, uint32_t offset, uint32_t length) {
    uint64_t physical = pci_memory_base(card, bar) + offset;
    uint64_t first = physical & ~(uint64_t)(PAGE_SIZE - 1);
    volatile uint8_t *start = NULL;
    for (uint64_t page = first; page < physical + length; page += PAGE_SIZE) {
        volatile uint8_t *mapped = vmm_map_hardware(page);
        if (start == NULL) start = mapped + (physical - first);
    }
    return start;
}

bool virtio_start(struct pci_device card, struct virtio_device *device, uint32_t features) {
    pci_enable_io_and_dma(card);
    memset(device, 0, sizeof(*device));

    // The card's list of "capabilities" says where each block lives.
    for (uint8_t at = read_config8(card, 0x34) & 0xFC; at != 0; at = read_config8(card, at + 1) & 0xFC) {
        if (read_config8(card, at) != 0x09) continue;
        uint8_t kind = read_config8(card, at + 3), bar = read_config8(card, at + 4);
        uint32_t offset = pci_read32(card, at + 8), length = pci_read32(card, at + 12);
        if (kind == KIND_COMMON) device->common = map_block(card, bar, offset, length);
        if (kind == KIND_DEVICE) device->settings = map_block(card, bar, offset, length);
        if (kind == KIND_NOTIFY) {
            device->notify = map_block(card, bar, offset, length);
            device->notify_step = pci_read32(card, at + 16);
        }
    }
    volatile uint8_t *c = device->common;
    if (c == NULL || device->notify == NULL) return false;

    mmio_write8(c + STATUS, 0);
    while (mmio_read8(c + STATUS) != 0) { }
    mmio_write8(c + STATUS, STATUS_SEEN | STATUS_DRIVER);
    mmio_write32(c + DEVICE_FEATURE_SELECT, 0);
    uint32_t offered = mmio_read32(c + DEVICE_FEATURE);
    mmio_write32(c + DRIVER_FEATURE_SELECT, 0);
    mmio_write32(c + DRIVER_FEATURE, offered & features);
    mmio_write32(c + DRIVER_FEATURE_SELECT, 1);
    mmio_write32(c + DRIVER_FEATURE, 1);       // "we speak the modern version"
    mmio_write8(c + STATUS, STATUS_SEEN | STATUS_DRIVER | STATUS_FEATURES);
    return (mmio_read8(c + STATUS) & STATUS_FEATURES) != 0;
}

static void write_address(volatile uint8_t *where, const void *pointer) {
    uint64_t physical = pmm_physical_address(pointer);
    mmio_write32(where, (uint32_t)physical);
    mmio_write32(where + 4, (uint32_t)(physical >> 32));
}

bool virtio_queue_start(struct virtio_device *device, uint16_t number, struct virtio_queue *queue) {
    volatile uint8_t *c = device->common;
    mmio_write16(c + QUEUE_SELECT, number);
    uint16_t size = mmio_read16(c + QUEUE_SIZE);
    if (size == 0) return false;
    if (size > VIRTIO_QUEUE_MAX) size = VIRTIO_QUEUE_MAX;
    mmio_write16(c + QUEUE_SIZE, size);

    // One page is plenty for all three parts of a 64-entry queue.
    uint8_t *page = pmm_alloc_pages(1);
    if (page == NULL) return false;
    memset(page, 0, PAGE_SIZE);
    memset(queue, 0, sizeof(*queue));
    queue->size = size;
    queue->number = number;
    queue->descriptors = (struct virtio_descriptor *)page;
    queue->offered = (volatile uint16_t *)(page + 1024);
    queue->used = page + 2048;
    queue->offered[0] = 1;                       // no interrupts, please: we look for ourselves
    write_address(c + QUEUE_DESCRIPTORS, page);
    write_address(c + QUEUE_OFFERED, page + 1024);
    write_address(c + QUEUE_USED, page + 2048);
    mmio_write16(c + QUEUE_VECTOR, 0xFFFF);
    queue->doorbell = device->notify + (uint32_t)mmio_read16(c + QUEUE_NOTIFY_OFFSET) * device->notify_step;
    mmio_write16(c + QUEUE_ENABLE, 1);
    return true;
}

void virtio_ready(struct virtio_device *device) {
    mmio_write8(device->common + STATUS, STATUS_SEEN | STATUS_DRIVER | STATUS_FEATURES | STATUS_GO);
}

void virtio_offer(struct virtio_queue *queue, uint16_t first) {
    queue->offered[2 + queue->offered_index % queue->size] = first;
    cpu_device_barrier();
    queue->offered_index++;
    queue->offered[1] = queue->offered_index;
    cpu_device_barrier();
}

void virtio_ring(struct virtio_queue *queue) {
    mmio_write16(queue->doorbell, queue->number);
}

bool virtio_take(struct virtio_queue *queue, uint16_t *first, uint32_t *length) {
    if (*(volatile uint16_t *)(queue->used + 2) == queue->used_seen) {
        return false;
    }
    cpu_device_barrier();
    const volatile uint32_t *entry = (const volatile uint32_t *)(queue->used + 4)
                                   + (queue->used_seen % queue->size) * 2;
    *first = (uint16_t)entry[0];
    *length = entry[1];
    queue->used_seen++;
    return true;
}
