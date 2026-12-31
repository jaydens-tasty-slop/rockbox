/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The round buttons of the viewfinder. */
#ifndef CAMERA_CONTROLS_H
#define CAMERA_CONTROLS_H

#include "lib/ui/ui.h"

enum shutter_look {
    SHUTTER_OFF,                        /* there is no picture to take */
    SHUTTER_PHOTO,
    SHUTTER_VIDEO,
    SHUTTER_RECORDS,                    /* it stops the video */
    SHUTTER_COUNTS,                     /* the self-timer runs */
};

/* `left`: ticks until the photo, of `total`, for SHUTTER_COUNTS */
void shutter_draw(struct rect r, enum shutter_look look, int left, int total,
                  int id);
/* It closes and opens: call when a photo is taken */
void shutter_snap(void);

void timer_button_draw(struct rect r, int seconds, int id);
void sound_button_draw(struct rect r, bool on, int id);

#endif
