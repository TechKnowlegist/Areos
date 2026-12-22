// power.c - turning the computer off, or restarting it.

#include "power.h"
#include "console.h"
#include "graphics.h"
#include "timer.h"
#include "interrupts.h"
#include "platform.h"
#include "settings.h"
#include "storage.h"
#include "cpu.h"
#include "lang_en.h"

// Nothing should be lost when the power goes.
static void save_everything(void) {
    settings_save(true);
    storage_close_all();
}

void power_off(void) {
    save_everything();
    graphics_stop();  // so any message below can be seen
    console_print(STR_TURNING_OFF "\n");
    platform_power_off();
    // Powering off takes a moment. If we're still here after a second,
    // the machine didn't turn off by itself.
    interrupts_enable();
    timer_sleep_ms(1000);
    console_set_color(COLOR_WARNING);
    console_print(STR_OFF_FAILED "\n");
    cpu_halt_forever();
}

void power_restart(void) {
    save_everything();
    graphics_stop();
    console_print(STR_RESTARTING "\n");
    platform_restart();
    cpu_halt_forever();
}
