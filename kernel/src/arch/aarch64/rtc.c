// rtc.c - the real-time clock on ARM (a "PL031" chip).
//
// It has just one number: how many seconds have passed since the start of
// 1970. Turning that into a date is up to us.

#include <stdbool.h>
#include "rtc.h"
#include "mmio.h"
#include "platform_arm.h"
#include "vmm.h"

struct date_time rtc_now(void) {
    static volatile uint8_t *clock = NULL;
    if (clock == NULL) {
        clock = vmm_map_hardware(PLATFORM_CLOCK);
    }
    uint32_t seconds = mmio_read32(clock);
    uint32_t days = seconds / 86400;
    seconds %= 86400;

    uint32_t year = 1970;
    for (;;) {
        bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        uint32_t length = leap ? 366 : 365;
        if (days < length) break;
        days -= length;
        year++;
    }
    static const uint8_t month_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    uint32_t month = 0;
    for (;;) {
        uint32_t length = month_days[month] + (month == 1 && leap ? 1u : 0u);
        if (days < length) break;
        days -= length;
        month++;
    }
    struct date_time t = {
        .second = (uint8_t)(seconds % 60),
        .minute = (uint8_t)(seconds / 60 % 60),
        .hour   = (uint8_t)(seconds / 3600),
        .day    = (uint8_t)(days + 1),
        .month  = (uint8_t)(month + 1),
        .year   = (uint16_t)year,
    };
    return t;
}
