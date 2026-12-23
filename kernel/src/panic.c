// panic.c - the AREOS crash screen.

#include "panic.h"
#include "console.h"
#include "splash.h"
#include "cpu.h"
#include "interrupts.h"
#include "lang_en.h"

static const char *cpu_error_names[32] = STR_CPU_ERROR_NAMES;

// The friendly part, the same for every crash.
static void print_header(void) {
    interrupts_disable();  // nothing should interrupt the crash screen
    splash_stop();
    console_pause_screen(false);  // even if a program was showing graphics
    console_clear();
    console_set_color(COLOR_GREEN);
    console_print(STR_PANIC_TITLE "\n");
    console_set_color(COLOR_BLUE);
    console_print(STR_PANIC_CALM "\n\n");
    console_set_color(COLOR_DIM);
    console_print(STR_PANIC_DETAILS "\n");
    console_set_color(COLOR_WARNING);
}

static void print_footer(void) {
    console_set_color(COLOR_DIM);
    console_print("\n" STR_PANIC_HINT "\n");
    console_hide_cursor();
}

void kernel_panic(const char *reason, const char *file, int line) {
    print_header();
    console_print("  " STR_PANIC_ERROR);
    console_print(reason);
    console_print("\n  " STR_PANIC_WHERE);
    console_print(file);
    console_print(":");
    console_print_number((uint64_t)line);
    console_print("\n");
    print_footer();
    cpu_halt_forever();
}

void kernel_panic_cpu(struct interrupt_frame *frame) {
    print_header();

    console_print("  " STR_PANIC_ERROR);
    console_print(cpu_error_names[frame->vector]);
    console_print(" (CPU error ");
    console_print_number(frame->vector);
    console_print(")\n  " STR_PANIC_WHERE);
    console_print_hex(frame_where(frame));
    console_print("\n");

    if (frame->vector == ERROR_PAGE_FAULT) {
        console_print("  " STR_PANIC_BAD_ADDRESS);
        console_print_hex(frame_bad_address(frame));
        console_print("\n");
    }

    console_set_color(COLOR_DIM);
    console_print("\n  " STR_PANIC_REGISTERS "\n  ");
    frame_print_registers(frame);
    console_print("\n");

    print_footer();
    cpu_halt_forever();
}
