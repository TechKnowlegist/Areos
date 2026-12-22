#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limine.h>
#include "net.h"
#include "cpu.h"
#include "speech.h"
#include "console.h"
#include "lang_en.h"
#include "shell.h"
#include "pmm.h"
#include "heap.h"
#include "vmm.h"
#include "panic.h"
#include "files.h"
#include "graphics.h"
#include "text.h"
#include "interrupts.h"
#include "timer.h"
#include "platform.h"
#include "serial.h"
#include "settings.h"
#include "storage.h"

// Set the base revision to 6, this is recommended as this is the latest
// base revision described by the Limine boot protocol specification.
// See specification for further info.

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

// The Limine requests can be placed anywhere, but it is important that
// the compiler does not optimise them away, so, usually, they should
// be made volatile or equivalent, _and_ they should be accessed at least
// once or marked as used with the "used" attribute as done here.

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

// Ask Limine for the memory map (which parts of RAM we can use)...
__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

// ...and for the "higher half direct map": all of physical memory,
// mapped at one fixed offset so the kernel can reach any of it.
__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

// ...and for the apps, which Limine loads into memory for us.
__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID,
    .revision = 0
};

// ...and for the command line from the boot menu ("text" = no desktop).
__attribute__((used, section(".limine_requests")))
static volatile struct limine_executable_cmdline_request cmdline_request = {
    .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID,
    .revision = 0
};

// Finally, define the start and end markers for the Limine requests.
// These can also be moved anywhere, to any .c file, as seen fit.

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

// Halt and catch fire function.
static void hcf(void) {
    cpu_halt_forever();
}

// The following will be our kernel's entry point.
// If renaming kmain() to something else, make sure to change the
// linker script accordingly.
void kmain(void) {
    // Ensure the bootloader actually understands our base revision (see spec).
    if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) {
        hcf();
    }

    // Ensure we got a framebuffer.
    if (framebuffer_request.response == NULL
     || framebuffer_request.response->framebuffer_count < 1) {
        hcf();
    }

    // Use the first screen.
    struct limine_framebuffer *framebuffer = framebuffer_request.response->framebuffers[0];

    // Ensure the framebuffer has 32-bit RGB pixels, the only kind we handle.
    if (framebuffer->memory_model != LIMINE_FRAMEBUFFER_RGB || framebuffer->bpp != 32) {
        hcf();
    }

    cpu_enable_floating_point();  // for the speech engine
    serial_init();  // first, so the terminal mirror catches everything
    console_init(framebuffer);
    graphics_init(framebuffer);

    // Set up memory. The console already works, so if this fails the
    // crash screen can show why.
    if (memmap_request.response == NULL || hhdm_request.response == NULL) {
        PANIC("The bootloader didn't tell us about memory");
    }
    pmm_init(memmap_request.response, hhdm_request.response->offset);
    vmm_init(hhdm_request.response->offset);
    serial_connect();
    platform_screen_init(framebuffer);
    console_init(framebuffer);    // again, in case the screen just changed size
    graphics_init(framebuffer);

    console_set_color(COLOR_GREEN);
    console_print(STR_BOOT_TITLE "\n");
    console_set_color(COLOR_BLUE);
    console_print(STR_BOOT_SLOGAN "\n\n");

    console_set_color(COLOR_WARNING);
    console_print(STR_DEV_WARNING_1 "\n");
    console_print(STR_DEV_WARNING_2 "\n");
    console_set_color(COLOR_DIM);
    console_print(STR_REAL_MACHINE "\n\n");

    // The rest of the memory system.
    heap_init();
    files_init(module_request.response);

    // Set up interrupts: the CPU's error handling, the timer, the keyboard and mouse.
    platform_init();
    interrupts_init();
    timer_init();
    platform_input_init();
    interrupts_enable();

    console_set_color(COLOR_DIM);
    console_print(STR_BOOT_MEMORY_1);
    console_print_number(pmm_total_bytes() / (1024 * 1024));
    console_print(STR_BOOT_MEMORY_2 "\n");
    console_print(STR_BOOT_TIMER "\n");
    console_print(STR_BOOT_APPS_1);
    console_print_number(files_count());
    console_print(STR_BOOT_APPS_2 "\n");

    // The network (before any program starts: see vmm_map_hardware).
    net_init();

    // The disk, and everything you chose last time.
    switch (storage_init()) {
    case STORAGE_READY:   console_print(STR_BOOT_DISK_READY "\n"); break;
    case STORAGE_NEW:     console_print(STR_BOOT_DISK_NEW "\n"); break;
    case STORAGE_STRANGE: console_print(STR_BOOT_DISK_STRANGE "\n"); break;
    case STORAGE_NONE:    console_print(STR_BOOT_DISK_NONE "\n"); break;
    }
    settings_load();

    // The built-in screen reader: a voice, through the sound card.
    speech_init();
    console_print("\n");

    console_set_color(COLOR_GREEN);
    console_print(STR_SHELL_BANNER "\n");
    console_set_color(COLOR_DIM);
    console_print(STR_SHELL_HINT "\n\n");

    // Start the desktop, unless the boot menu asked for text only.
    bool text_only = cmdline_request.response != NULL
                  && text_contains(cmdline_request.response->cmdline, "text");

    // Hand control to the command line. It never comes back.
    shell_run(text_only ? NULL : "desktop");
}
