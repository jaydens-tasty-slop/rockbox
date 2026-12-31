/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The settings, which are kept in a file. */
#ifndef CAMERA_SAVED_H
#define CAMERA_SAVED_H

#include "device.h"

enum quality { QUALITY_SMALL, QUALITY_NORMAL, QUALITY_BEST, QUALITIES };

/* The layout is the file's: a change needs a new version */
struct saved {
    uint32_t magic, version;
    uint8_t use;                        /* enum camera_use */
    uint8_t thirds;                     /* marks beside the picture */
    uint8_t timer_seconds;              /* 0: off */
    uint8_t sound;                      /* in videos */
    uint8_t quality[CAMERA_USES];
    uint8_t spare[2];
    /* 0 x 0, or one the camera hasn't got: its usual one */
    struct { int16_t width, height; } size[CAMERA_USES];
};

extern struct saved saved;

void saved_load(void);
void saved_save(void);                  /* writes the file if it changed */

#endif
