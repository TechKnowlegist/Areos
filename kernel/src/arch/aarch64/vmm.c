// vmm.c - Virtual Memory Manager, ARM64.
//
// ARM64 page tables work like the ones on PCs: 4 levels, 512 entries each,
// 4 KB pages. The differences:
//   - The processor has TWO top tables: TTBR1 for the kernel's half of memory
//     and TTBR0 for the program's half. So switching programs only changes
//     TTBR0, and the kernel's half needs no copying.
//   - How a page may be cached is a number picking from a menu (MAIR).
//     The bootloader fills in 0 = normal memory; we add one for hardware.
//
// An address space's "handle" is the physical address of its top table.

#include "vmm.h"
#include "screen.h"
#include "cpu.h"
#include "pmm.h"
#include "memory.h"
#include "panic.h"

#define ENTRY_PRESENT    (1ULL << 0)
#define ENTRY_TABLE      (1ULL << 1)   // points at another table, or is a 4 KB page (not a big one)
#define ENTRY_KIND(n)    ((uint64_t)(n) << 2)   // which MAIR menu item
#define ENTRY_KIND_MASK  ENTRY_KIND(7)
#define ENTRY_USER       (1ULL << 6)   // level 0 (programs) may use it
#define ENTRY_SHARED     (3ULL << 8)   // kept in step between processors and devices
#define ENTRY_ACCESSED   (1ULL << 10)  // or the processor stops to tell us about first use
#define ENTRY_NOT_GLOBAL (1ULL << 11)
#define ENTRY_KERNEL_NO_RUN (1ULL << 53)
#define ENTRY_USER_NO_RUN   (1ULL << 54)
#define ENTRY_ADDRESS    0x0000FFFFFFFFF000ULL

#define KIND_NORMAL    0
#define KIND_HARDWARE  7   // our addition: never cached, never reordered

#define ENTRIES_PER_TABLE 512

static uint64_t hhdm = 0;
static uint64_t kernel_top = 0;     // TTBR1's table
static uint64_t no_program = 0;     // an empty table, for when no program is running

static uint64_t *physical_to_pointer(uint64_t physical) {
    return (uint64_t *)(physical + hhdm);
}

// Forget every remembered translation.
static void forget_translations(void) {
    asm volatile ("dsb ishst; tlbi vmalle1is; dsb ish; isb" : : : "memory");
}

void vmm_init(uint64_t hhdm_offset) {
    hhdm = hhdm_offset;
    kernel_top = cpu_read_register(ttbr1_el1) & ENTRY_ADDRESS;

    uint64_t menu = cpu_read_register(mair_el1);
    menu &= ~(0xFFULL << (8 * KIND_HARDWARE));   // 0x00 means "device memory, the strictest kind"
    cpu_write_register(mair_el1, menu);
    cpu_settle();

    // System settings the bootloader leaves open.
    uint64_t control = cpu_read_register(sctlr_el1);
    control &= ~(1ULL << 1);    // let numbers sit at uneven addresses
    control &= ~(1ULL << 19);   // writable memory may hold code (programs do that)
    control |= (1ULL << 14) | (1ULL << 15) | (1ULL << 26);  // cache instructions for programs
    control |= (1ULL << 16) | (1ULL << 18);                 // ...and resting
    control |= (1ULL << 23);    // the kernel may read a program's memory during a system call
    cpu_write_register(sctlr_el1, control);
    cpu_settle();
    if ((cpu_read_register(id_aa64mmfr1_el1) >> 20 & 0xF) != 0) {
        asm volatile (".arch_extension pan\n msr pan, #0");
    }

    uint64_t *empty = pmm_alloc_pages(1);
    if (empty == NULL) {
        PANIC("Out of memory while setting up memory");
    }
    memset(empty, 0, PAGE_SIZE);
    no_program = (uint64_t)empty - hhdm;
    vmm_switch_to_kernel();
}

static size_t index_at(uint64_t virtual_address, int level) {
    return (virtual_address >> (12 + 9 * level)) & 0x1FF;
}

// Find the table that `entry` points to. If missing and `create` is set,
// make a new empty one. Returns NULL if missing (and not created), or if
// `entry` is one big page.
static uint64_t *next_level(uint64_t *entry, bool create) {
    if (*entry & ENTRY_PRESENT) {
        if (!(*entry & ENTRY_TABLE)) {
            return NULL;
        }
        return physical_to_pointer(*entry & ENTRY_ADDRESS);
    }
    if (!create) {
        return NULL;
    }
    uint64_t *table = pmm_alloc_pages(1);
    if (table == NULL) {
        return NULL;
    }
    memset(table, 0, PAGE_SIZE);
    asm volatile ("dsb ishst" : : : "memory");   // the empty table first, then the pointer to it
    *entry = ((uint64_t)table - hhdm) | ENTRY_PRESENT | ENTRY_TABLE;
    return table;
}

// Walk to the last entry for an address. Returns NULL if impossible.
static uint64_t *find_entry(uint64_t top, uint64_t virtual_address, bool create) {
    uint64_t *table = physical_to_pointer(top);
    for (int level = 3; level >= 1; level--) {
        table = next_level(&table[index_at(virtual_address, level)], create);
        if (table == NULL) {
            return NULL;
        }
    }
    return &table[index_at(virtual_address, 0)];
}

volatile void *vmm_map_hardware(uint64_t physical) {
    physical &= ~(uint64_t)(PAGE_SIZE - 1);
    uint64_t virtual_address = physical + hhdm;
    uint64_t *entry = find_entry(kernel_top, virtual_address, true);
    if (entry == NULL) {
        PANIC("Couldn't reach a piece of hardware");
    }
    uint64_t wanted = physical | ENTRY_PRESENT | ENTRY_TABLE | ENTRY_KIND(KIND_HARDWARE)
                    | ENTRY_ACCESSED | ENTRY_KERNEL_NO_RUN | ENTRY_USER_NO_RUN;
    if (*entry != wanted) {
        // Changing a mapping has to go through "nothing here" first.
        *entry = 0;
        forget_translations();
        *entry = wanted;
        asm volatile ("dsb ishst; isb" : : : "memory");
    }
    return (volatile void *)virtual_address;
}

void vmm_map_screen_as_memory(void *address, size_t bytes) {
    // On our virtual machine the screen is ordinary memory that QEMU looks
    // at. Treating it as such is faster, and keeps QEMU's view and ours the
    // same when AREOS runs directly on a real processor.
    uint64_t end = (uint64_t)address + bytes;
    for (uint64_t page = (uint64_t)address & ~(uint64_t)(PAGE_SIZE - 1); page < end; ) {
        uint64_t *table = physical_to_pointer(kernel_top);
        int level = 3;
        uint64_t *entry = &table[index_at(page, level)];
        while (level > 0 && (*entry & ENTRY_PRESENT) && (*entry & ENTRY_TABLE)) {
            table = physical_to_pointer(*entry & ENTRY_ADDRESS);
            level--;
            entry = &table[index_at(page, level)];
        }
        if (*entry & ENTRY_PRESENT) {
            uint64_t wanted = (*entry & ~ENTRY_KIND_MASK) | ENTRY_KIND(KIND_NORMAL) | ENTRY_SHARED;
            if (*entry != wanted) {
                *entry = 0;
                forget_translations();
                *entry = wanted;
                asm volatile ("dsb ishst; isb" : : : "memory");
            }
        }
        uint64_t size = (uint64_t)PAGE_SIZE << (9 * level);
        page = (page & ~(size - 1)) + size;
    }
}

// ---- Address spaces for programs ----

uint64_t vmm_create_address_space(void) {
    uint64_t *top = pmm_alloc_pages(1);
    if (top == NULL) {
        return 0;
    }
    memset(top, 0, PAGE_SIZE);
    return (uint64_t)top - hhdm;
}

bool vmm_map_user_pages(uint64_t space, uint64_t virtual_address, size_t pages) {
    virtual_address &= ~(uint64_t)(PAGE_SIZE - 1);
    if (virtual_address == 0 || virtual_address + pages * PAGE_SIZE > USER_SPACE_END) {
        return false;
    }
    for (size_t i = 0; i < pages; i++) {
        uint64_t *entry = find_entry(space, virtual_address + i * PAGE_SIZE, true);
        if (entry == NULL) {
            return false;
        }
        if (*entry & ENTRY_PRESENT) {
            continue;  // already mapped (two pieces of a program share a page)
        }
        void *page = pmm_alloc_pages(1);
        if (page == NULL) {
            return false;
        }
        memset(page, 0, PAGE_SIZE);
        *entry = ((uint64_t)page - hhdm) | ENTRY_PRESENT | ENTRY_TABLE | ENTRY_USER
               | ENTRY_KIND(KIND_NORMAL) | ENTRY_SHARED | ENTRY_ACCESSED
               | ENTRY_NOT_GLOBAL | ENTRY_KERNEL_NO_RUN;
    }
    asm volatile ("dsb ishst; isb" : : : "memory");
    return true;
}

// ARM keeps instructions and data in separate caches. After writing a
// program into memory, push it out where instructions are read from.
static void make_runnable(const uint8_t *start, size_t length) {
    uint64_t line = 4ULL << (cpu_read_register(ctr_el0) >> 16 & 0xF);
    uint64_t end = (uint64_t)start + length;
    for (uint64_t p = (uint64_t)start & ~(line - 1); p < end; p += line) {
        asm volatile ("dc cvau, %0" : : "r"(p) : "memory");
    }
}

bool vmm_copy_to_user(uint64_t space, uint64_t virtual_address, const void *data, size_t length) {
    const uint8_t *source = data;
    while (length > 0) {
        uint64_t *entry = find_entry(space, virtual_address, false);
        if (entry == NULL || !(*entry & ENTRY_PRESENT)) {
            return false;
        }
        // Write through the kernel's view of that physical page.
        size_t offset = virtual_address % PAGE_SIZE;
        size_t chunk = PAGE_SIZE - offset;
        if (chunk > length) {
            chunk = length;
        }
        uint8_t *destination = (uint8_t *)physical_to_pointer(*entry & ENTRY_ADDRESS) + offset;
        memcpy(destination, source, chunk);
        make_runnable(destination, chunk);
        source += chunk;
        virtual_address += chunk;
        length -= chunk;
    }
    asm volatile ("dsb ish; ic ialluis; dsb ish; isb" : : : "memory");
    return true;
}

void vmm_switch_to(uint64_t space) {
    asm volatile ("dsb ish" : : : "memory");
    cpu_write_register(ttbr0_el1, space);
    cpu_settle();
    forget_translations();
}

void vmm_switch_to_kernel(void) {
    vmm_switch_to(no_program);
}

// Free a table and everything below it. `level` 1 tables point at pages.
static void free_table(uint64_t *table, int level) {
    for (int i = 0; i < ENTRIES_PER_TABLE; i++) {
        if (!(table[i] & ENTRY_PRESENT)) {
            continue;
        }
        uint64_t *below = physical_to_pointer(table[i] & ENTRY_ADDRESS);
        if (level > 1) {
            free_table(below, level - 1);
        } else {
            pmm_free_pages(below, 1);
        }
    }
    pmm_free_pages(table, 1);
}

void vmm_destroy_address_space(uint64_t space) {
    free_table(physical_to_pointer(space), 4);
}

bool vmm_user_range_ok(uint64_t address, size_t length) {
    if (address + length < address || address + length > USER_SPACE_END) {
        return false;  // wraps around, or reaches into the kernel half
    }
    uint64_t space = cpu_read_register(ttbr0_el1) & ENTRY_ADDRESS;
    uint64_t end = address + length;
    for (uint64_t page = address & ~(uint64_t)(PAGE_SIZE - 1); page < end; page += PAGE_SIZE) {
        uint64_t *entry = find_entry(space, page, false);
        if (entry == NULL || (*entry & (ENTRY_PRESENT | ENTRY_USER)) != (ENTRY_PRESENT | ENTRY_USER)) {
            return false;
        }
    }
    return true;
}
