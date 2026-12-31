/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the user chose, kept from one visit to the next. */
#ifndef VISUALIZER_OPTIONS_H
#define VISUALIZER_OPTIONS_H

#include "plugin.h"

enum view_id {
    VIEW_METERS, VIEW_SCOPE, VIEW_SPECTRUM, VIEW_SPECTROGRAM, VIEW_TIDE,
    VIEW_BLOOM,
    VIEW_COUNT
};

enum option_id {
    OPTION_SPEED,              /* how fast things fall and scroll */
    OPTION_SCALE,
    OPTION_RANGE,
    OPTION_FREQUENCIES,
    OPTION_WINDOW,
    OPTION_SCOPE_TIME,
    OPTION_SCOPE_HEIGHT,
    OPTION_COLORS,
    OPTION_AWAKE,
    OPTION_COUNT
};

/* The values that code asks about by name; the rest index a table */
enum { SPEED_SLOW, SPEED_NORMAL, SPEED_FAST };
enum { SCALE_DECIBELS, SCALE_LINEAR };
enum { FREQUENCIES_LOGARITHMIC, FREQUENCIES_LINEAR };
enum { HEIGHT_AUTOMATIC };              /* then 1, 2, 4 and 8 times */

struct options {
    int32_t version;
    uint8_t view;
    uint8_t styles[VIEW_COUNT];
    uint8_t values[OPTION_COUNT];
};
extern struct options options;

void options_load(void);
void options_save(void);
/* The app's menu, until the user leaves it */
void options_menu(void);

#endif
