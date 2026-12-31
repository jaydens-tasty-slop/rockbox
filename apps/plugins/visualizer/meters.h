/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Level meters: what they measure (view_meters.c) and their two faces, a
 * needle (view_dials.c) and a bar (view_bars.c). */
#ifndef VISUALIZER_METERS_H
#define VISUALIZER_METERS_H

#include "level.h"
#include "lib/ui/ui.h"

struct meter {
    int64_t mean;               /* of the squares, over the last moments */
    int level;                  /* the same as a level */
    struct falling_level peak;  /* of single samples */
    int clipped;                /* ticks the warning still shows */
};

/* The channel's name: "" when there is only one */
const char *meter_name(int channel);
/* The highest peak, for people to read */
void meter_peak_text(const struct meter *meter, char *text, size_t size);
ui_color meter_peak_color(const struct meter *meter);

struct meter_face {
    void (*enter)(void);
    /* The parts of the area that show something else now */
    void (*changed)(struct rect area, int channel, const struct meter *meter);
    void (*draw)(struct rect area, int channel, const struct meter *meter);
};
extern const struct meter_face dial_face, bar_face;

#endif
