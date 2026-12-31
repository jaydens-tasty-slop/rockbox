/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The lights: a screen of one colour. Each kind has a strip of colours,
 * which the user goes along sideways, and keeps its own place on it. */
#ifndef AMBIENT_LIGHT_H
#define AMBIENT_LIGHT_H

#include "lib/ui/ui.h"
#include "plugintexts/ambient.h"

enum light_id {
    LIGHT_LAMP, LIGHT_READING, LIGHT_NIGHT, LIGHT_SIGNAL,
    LIGHT_COUNT
};

#define STRIP_LENGTH 240                /* places along the strip */
#define MAX_STRIP_STOPS 13

struct light {
    ui_text_id name;
    struct { ui_color color; ui_text_id name; } strip[MAX_STRIP_STOPS];
    uint8_t first_place, first_brightness;
    uint8_t brightest;                  /* percent */
    bool goes_round;                    /* with keys, from end to end */
};
extern const struct light lights[LIGHT_COUNT];

/* The colour at a place, with the user's choice of strength */
ui_color light_color(const struct light *light, int place);
ui_text_id light_color_name(const struct light *light, int place);

/* ---- the signal light ---- */

/* None flashes three times a second or more: from there on flashes can bring
 * on a seizure */
enum signal_pattern { SIGNAL_SLOW, SIGNAL_FLASH, SIGNAL_QUICK, SIGNAL_SOS,
                      SIGNAL_COUNT };
#define SIGNAL_STEP (HZ / 4)            /* it goes on or off at these */
extern const ui_text_id signal_names[SIGNAL_COUNT];
bool signal_is_lit(enum signal_pattern pattern, long since_start);

#endif
