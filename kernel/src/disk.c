// disk.c - the disk driver.
//
// Every request is a chain of three buffers: what we want (read or write,
// and where), the data, and one byte where the disk says how it went.

#include <stddef.h>
#include "disk.h"
#include "cpu.h"
#include "memory.h"
#include "mmio.h"
#include "pci.h"
#include "pmm.h"
#include "virtio.h"

#define VIRTIO_VENDOR   0x1AF4
#define DISK_MODERN     0x1042
#define DISK_OLDER_ID   0x1001     // the same disk, also able to talk the old way

#define FEATURE_SAVE    (1u << 9)  // it knows "save now"

#define REQUEST_READ    0
#define REQUEST_WRITE   1
#define REQUEST_SAVE    4

struct request {
    uint32_t kind;
    uint32_t unused;
    uint64_t sector;
};

// Data goes through this buffer, because the disk needs it in one piece of
// real memory, and a program's memory may be scattered about.
#define BUFFER_PAGES   32
#define BUFFER_SECTORS (BUFFER_PAGES * PAGE_SIZE / SECTOR_SIZE)

static struct virtio_device device;
static struct virtio_queue queue;
static struct request *request;
static volatile uint8_t *answer;
static uint8_t *buffer;
static uint64_t sectors = 0;

bool disk_start(void) {
    struct pci_device card;
    if (!pci_find(VIRTIO_VENDOR, DISK_MODERN, &card) && !pci_find(VIRTIO_VENDOR, DISK_OLDER_ID, &card)) {
        return false;
    }
    uint8_t *page = pmm_alloc_pages(1);
    buffer = pmm_alloc_pages(BUFFER_PAGES);
    if (page == NULL || buffer == NULL) return false;
    request = (struct request *)page;
    answer = page + 64;
    if (!virtio_start(card, &device, FEATURE_SAVE) || device.settings == NULL
        || !virtio_queue_start(&device, 0, &queue)) {
        return false;
    }
    virtio_ready(&device);
    sectors = mmio_read32(device.settings) | (uint64_t)mmio_read32(device.settings + 4) << 32;
    return sectors > 0;
}

uint64_t disk_sectors(void) {
    return sectors;
}

static bool ask(uint32_t kind, uint64_t sector, uint32_t bytes) {
    request->kind = kind;
    request->unused = 0;
    request->sector = sector;
    *answer = 0xFF;

    struct virtio_descriptor *d = queue.descriptors;
    d[0] = (struct virtio_descriptor){ pmm_physical_address(request), sizeof(*request), VIRTIO_MORE, bytes > 0 ? 1 : 2 };
    d[1] = (struct virtio_descriptor){ pmm_physical_address(buffer), bytes,
        VIRTIO_MORE | (kind == REQUEST_READ ? VIRTIO_DEVICE_WRITES : 0), 2 };
    d[2] = (struct virtio_descriptor){ pmm_physical_address((const void *)answer), 1, VIRTIO_DEVICE_WRITES, 0 };
    virtio_offer(&queue, 0);
    virtio_ring(&queue);
    uint16_t first;
    uint32_t length;
    while (!virtio_take(&queue, &first, &length)) {
        // The disk is quick: just wait for it.
    }
    return *answer == 0;
}

bool disk_read_sectors(uint64_t first, uint32_t count, void *to) {
    uint8_t *out = to;
    while (count > 0) {
        uint32_t now = count < BUFFER_SECTORS ? count : BUFFER_SECTORS;
        if (first + now > sectors || !ask(REQUEST_READ, first, now * SECTOR_SIZE)) return false;
        memcpy(out, buffer, now * SECTOR_SIZE);
        out += now * SECTOR_SIZE;
        first += now;
        count -= now;
    }
    return true;
}

bool disk_write_sectors(uint64_t first, uint32_t count, const void *from) {
    const uint8_t *in = from;
    while (count > 0) {
        uint32_t now = count < BUFFER_SECTORS ? count : BUFFER_SECTORS;
        if (first + now > sectors) return false;
        memcpy(buffer, in, now * SECTOR_SIZE);
        if (!ask(REQUEST_WRITE, first, now * SECTOR_SIZE)) return false;
        in += now * SECTOR_SIZE;
        first += now;
        count -= now;
    }
    return true;
}

bool disk_save_now(void) {
    return ask(REQUEST_SAVE, 0, 0);
}
