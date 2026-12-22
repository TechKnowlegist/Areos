// screen.c - choosing the screen size on QEMU's ARM machine.
//
// The firmware only offers small, old-fashioned screen sizes. But this
// machine's screen ("ramfb") is just a piece of our memory that QEMU looks
// at, so we can tell QEMU to look at a bigger piece. We tell it through its
// "firmware configuration" device: a set of small named files.

#include <stddef.h>
#include "screen.h"
#include "memory.h"
#include "mmio.h"
#include "pmm.h"
#include "vmm.h"

#define CONFIG_DEVICE    0x09020000
#define CONFIG_DATA      0
#define CONFIG_SELECT    8
#define CONFIG_DMA       16

#define FILE_SIGNATURE   0x0000
#define FILE_LIST        0x0019
#define DMA_ERROR        1u
#define DMA_SELECT       8u
#define DMA_WRITE        16u

#define PIXELS_XRGB 0x34325258   // "XR24": 0x00RRGGBB

// This device writes numbers biggest part first.
static uint16_t swap16(uint16_t v) { return __builtin_bswap16(v); }
static uint32_t swap32(uint32_t v) { return __builtin_bswap32(v); }
static uint64_t swap64(uint64_t v) { return __builtin_bswap64(v); }

struct dma_request {
    uint32_t control;
    uint32_t length;
    uint64_t address;
};

struct screen_settings {
    uint64_t address;
    uint32_t pixel_format;
    uint32_t flags;
    uint32_t width, height, stride;
} __attribute__((packed));

static volatile uint8_t *device;

static void read_bytes(void *out, size_t count) {
    for (size_t i = 0; i < count; i++) ((uint8_t *)out)[i] = mmio_read8(device + CONFIG_DATA);
}

static bool find_file(const char *wanted, uint16_t *number) {
    mmio_write16(device + CONFIG_SELECT, swap16(FILE_LIST));
    uint32_t count;
    read_bytes(&count, 4);
    count = swap32(count);
    for (uint32_t i = 0; i < count && i < 256; i++) {
        struct { uint32_t size; uint16_t select, unused; char name[56]; } file;
        read_bytes(&file, sizeof(file));
        size_t n = 0;
        while (n < 55 && wanted[n] != '\0' && file.name[n] == wanted[n]) n++;
        if (wanted[n] == '\0' && file.name[n] == '\0') {
            *number = swap16(file.select);
            return true;
        }
    }
    return false;
}

void screen_choose_size(struct limine_framebuffer *screen, uint32_t width, uint32_t height) {
    device = vmm_map_hardware(CONFIG_DEVICE);
    char signature[4];
    mmio_write16(device + CONFIG_SELECT, swap16(FILE_SIGNATURE));
    read_bytes(signature, 4);
    if (signature[0] != 'Q' || signature[1] != 'E' || signature[2] != 'M' || signature[3] != 'U') return;
    uint16_t file;
    if (!find_file("etc/ramfb", &file)) return;

    uint64_t bytes = (uint64_t)width * height * 4;
    void *pixels = pmm_alloc_pages((bytes + PAGE_SIZE - 1) / PAGE_SIZE);
    uint8_t *page = pmm_alloc_pages(1);
    if (pixels == NULL || page == NULL) return;
    memset(pixels, 0, bytes);

    struct dma_request *request = (struct dma_request *)page;
    struct screen_settings *settings = (struct screen_settings *)(page + 64);
    settings->address = swap64(pmm_physical_address(pixels));
    settings->pixel_format = swap32(PIXELS_XRGB);
    settings->flags = 0;
    settings->width = swap32(width);
    settings->height = swap32(height);
    settings->stride = swap32(width * 4);
    request->control = swap32((uint32_t)file << 16 | DMA_SELECT | DMA_WRITE);
    request->length = swap32(sizeof(*settings));
    request->address = swap64(pmm_physical_address(settings));

    uint64_t where = pmm_physical_address(request);
    mmio_write32(device + CONFIG_DMA, swap32((uint32_t)(where >> 32)));
    mmio_write32(device + CONFIG_DMA + 4, swap32((uint32_t)where));   // this half starts it
    uint32_t control = swap32(*(volatile uint32_t *)&request->control);
    pmm_free_pages(page, 1);
    if (control != 0) {
        pmm_free_pages(pixels, (bytes + PAGE_SIZE - 1) / PAGE_SIZE);
        return;
    }
    screen->address = pixels;
    screen->width = width;
    screen->height = height;
    screen->pitch = width * 4;
}
