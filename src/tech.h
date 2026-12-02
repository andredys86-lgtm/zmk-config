#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define TECH_LAYER 7
#define TECH_LINES 6

/* Key codes sent by the &tech behavior:
 * 0-9 digits, 10 dot, 11 backspace, 12 clear the row,
 * 17 encoder clockwise, 18 encoder counter-clockwise,
 * 19 encoder button tap, 20 encoder button hold.
 * Returns the layer to switch to, or -1 when the layer stays. */
int tech_key(uint8_t key);
uint32_t tech_version(void);

/* One line of the screen. Positions are in pixels of the 128x64 display. */
struct tech_line {
    bool used;
    bool sel;      /* drawn inverted */
    bool list;     /* a list item: name only, left aligned */
    uint8_t font;  /* 10 or 14 */
    uint8_t y;
    uint8_t h;
    bool two;      /* combined result row with a second group */
    char label[16];
    char num[14];
    char unit[8];
    char label2[6];
    char num2[12];
    char unit2[4];
};

struct tech_view {
    uint32_t version;
    uint8_t nlines;
    struct tech_line line[TECH_LINES];
    uint8_t sb_y; /* scroll bar, sb_h == 0 means none */
    uint8_t sb_h;
};

void tech_get_view(struct tech_view *v);
