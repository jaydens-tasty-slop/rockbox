/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The camera while the viewfinder shows it: on, off, or resting after a time
 * in which nothing was done. */
#ifndef CAMERA_LIVE_H
#define CAMERA_LIVE_H

#include "device.h"

enum live_state {
    LIVE_OFF,
    LIVE_ON,
    LIVE_RESTING,               /* switched itself off */
    LIVE_MISSING,               /* there is no camera */
    LIVE_FAILED,
};

/* The mode of a use that the user has chosen; NULL: there is no camera */
const struct camera_mode *live_chosen_mode(enum camera_use use);

void live_start(enum camera_use use);
void live_stop(void);
enum live_state live_state(void);

/* The preview, until it is hidden or the camera goes off. draw_marks() draws
 * on each picture before the LCD gets it. */
void live_show(struct rect area, void (*draw_marks)(void));    /* or NULL */
void live_hide(void);
/* See to it that the framebuffer has the newest picture without marks, for
 * which it may have to wait for the next. false: there is none. */
bool live_remove_marks(void);
/* Where it is; empty: nowhere */
struct rect live_shown(void);
/* Something was done: don't rest yet */
void live_keep_on(void);

/* true: the state changed */
bool live_step(void);
/* camera_still() or something else said that it failed */
void live_set_failed(void);

#endif
