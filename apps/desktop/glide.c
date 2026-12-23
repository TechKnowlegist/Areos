// glide.c - small animations: buttons that light up gently, switches that slide.
//
// Give glide() a name for the thing (any number that's always the same for it) and
// where it should be, 0 to 255. It answers where it is now, and gets closer every
// frame. The first time a thing is seen, it starts at its target.

#include "desktop.h"

#define THINGS 256
#define HALF_LIFE_MS 45        // it covers half of what's left in this long

static struct { uint32_t name; int now; uint64_t when; } things[THINGS];     // now: 1/256ths
static bool moving = false, was_moving = false;
bool motion_on = true;

int glide(uint32_t name, int target) {
    if (name == 0) return target;
    uint32_t at = name * 2654435761u >> 24;
    int spot = -1, oldest = (int)at;
    for (int i = 0; i < 16; i++) {
        int k = (int)((at + (uint32_t)i) % THINGS);
        if (things[k].name == name) { spot = k; break; }
        if (things[k].when < things[oldest].when) oldest = k;
    }
    // Not seen for a while: don't animate from wherever it was back then.
    if (spot < 0 || now_ms - things[spot].when > 600 || !motion_on) {
        if (spot < 0) spot = oldest;
        things[spot].name = name;
        things[spot].now = target * 256;
        things[spot].when = now_ms;
        return target;
    }
    int passed = (int)(now_ms - things[spot].when), left = target * 256 - things[spot].now;
    if (left != 0) {
        int step = left * passed / (passed + HALF_LIFE_MS);
        if (left > -500 && left < 500 && passed > 0) step = left;
        things[spot].now += step;
        moving = true;
    }
    things[spot].when = now_ms;
    return things[spot].now / 256;
}

void glide_frame(void) {
    was_moving = moving;
    moving = false;
}

bool glide_moving(void) { return moving || was_moving; }
