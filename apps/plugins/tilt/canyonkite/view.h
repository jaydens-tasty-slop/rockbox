/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Canyon Kite looks like, in 3D: the canyon, its rings and the kite. */
#ifndef CANYONKITE_VIEW_H
#define CANYONKITE_VIEW_H

#include "lib/ui/ui.h"
#include "canyon.h"

/* A new flight */
void view_begin(const struct flight *flight);
/* After each step: the eye follows the kite, the tail swings */
void view_step(const struct flight *flight, enum flight_event event,
               int lean_x);
void view_draw(const struct flight *flight);

/* The start screen's picture: the canyon from its start */
void view_picture(struct rect r);

#endif
