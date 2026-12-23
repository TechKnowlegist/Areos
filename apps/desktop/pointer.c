// pointer.c - the mouse pointer: an arrow, resizing arrows, a text bar and a cross.
//
// Each shape is a polygon, written on a 32 x 32 grid. It's turned into dots at
// whatever size is needed, with smooth edges and a dark outline, and then kept.

#include "desktop.h"

void *malloc(size_t size);
void free(void *p);

struct corner { int8_t x, y; };
#define CORNERS 14

static const struct { int count, middle_x, middle_y; struct corner corners[CORNERS]; } shapes[POINTER_COUNT] = {
    [POINTER_ARROW] = { 7, 2, 2, { {2,2}, {2,26}, {8,21}, {12,30}, {16,28}, {12,19}, {20,19} } },
    [POINTER_TEXT] = { 12, 16, 16, { {11,5}, {21,5}, {21,8}, {17,8}, {17,24}, {21,24}, {21,27}, {11,27}, {11,24}, {15,24}, {15,8}, {11,8} } },
    [POINTER_CROSS] = { 12, 16, 16, { {15,4}, {17,4}, {17,15}, {28,15}, {28,17}, {17,17}, {17,28}, {15,28}, {15,17}, {4,17}, {4,15}, {15,15} } },
    [POINTER_SIDEWAYS] = { 10, 16, 16, { {3,16}, {10,9}, {10,14}, {22,14}, {22,9}, {29,16}, {22,23}, {22,18}, {10,18}, {10,23} } },
    [POINTER_UP_DOWN] = { 10, 16, 16, { {16,3}, {23,10}, {18,10}, {18,22}, {23,22}, {16,29}, {9,22}, {14,22}, {14,10}, {9,10} } },
    [POINTER_DOWNHILL] = { 10, 16, 16, { {7,7}, {17,7}, {13,11}, {21,19}, {25,15}, {25,25}, {15,25}, {19,21}, {11,13}, {7,17} } },
    [POINTER_UPHILL] = { 10, 16, 16, { {25,7}, {25,17}, {21,13}, {13,21}, {17,25}, {7,25}, {7,15}, {11,19}, {19,11}, {15,7} } },
};

static uint32_t *dots[POINTER_COUNT];     // 0xAARRGGBB
static int made_size[POINTER_COUNT];

// Is a point inside the polygon, and how far (squared) is it from its edge?
static bool inside(int shape, int px, int py, int unit, int64_t *distance2) {
    bool in = false;
    int n = shapes[shape].count;
    *distance2 = INT64_MAX;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        int64_t ax = shapes[shape].corners[i].x * unit, ay = shapes[shape].corners[i].y * unit;
        int64_t bx = shapes[shape].corners[j].x * unit, by = shapes[shape].corners[j].y * unit;
        if ((ay > py) != (by > py) && px < (bx - ax) * (py - ay) / (by - ay) + ax) in = !in;
        int64_t vx = bx - ax, vy = by - ay, length2 = vx * vx + vy * vy;
        int64_t along = (px - ax) * vx + (py - ay) * vy;
        if (along < 0) along = 0;
        if (along > length2) along = length2;
        int64_t dx = px - ax - along * vx / length2, dy = py - ay - along * vy / length2;
        if (dx * dx + dy * dy < *distance2) *distance2 = dx * dx + dy * dy;
    }
    return in;
}

static bool make(int shape, int size) {
    if (dots[shape] != NULL && made_size[shape] == size) return true;
    free(dots[shape]);
    dots[shape] = malloc(sizeof(uint32_t) * (size_t)size * (size_t)size);
    if (dots[shape] == NULL) return false;
    made_size[shape] = size;
    // Positions are in 1/32 of a dot, so one step of the 32 x 32 grid is `size`.
    int64_t outline = 32 + size;          // how thick the dark edge is, about 1 to 2 dots
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int fill = 0, edge = 0;
            for (int k = 0; k < 16; k++) {        // look at 16 places in each dot
                int64_t distance2;
                if (inside(shape, x * 32 + (k % 4) * 8 + 4, y * 32 + (k / 4) * 8 + 4, size, &distance2)) fill++;
                else if (distance2 < outline * outline) edge++;
            }
            int covered = fill + edge;
            uint32_t shade = covered == 0 ? 0 : (uint32_t)(fill * 255 / covered);
            dots[shape][y * size + x] = (uint32_t)(covered * 255 / 16) << 24 | shade << 16 | shade << 8 | shade;
        }
    }
    return true;
}

void pointer_place(int shape, int size, int *left, int *top) {
    *left = mouse_x - shapes[shape].middle_x * size / 32;
    *top = mouse_y - shapes[shape].middle_y * size / 32;
}

void pointer_draw(struct gui_canvas *c, int shape, int size) {
    int left, top;
    pointer_place(shape, size, &left, &top);
    if (!make(shape, size)) return;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            uint32_t dot = dots[shape][y * size + x];
            if (dot >> 24 == 0 || left + x < 0 || top + y < 0 || left + x >= c->width || top + y >= c->height) continue;
            uint32_t *to = &c->pixels[(size_t)(top + y) * (size_t)c->width + (size_t)(left + x)];
            *to = gui_blend(*to, dot & 0xFFFFFF, (int)(dot >> 24));
        }
    }
}
