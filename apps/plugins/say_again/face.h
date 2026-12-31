/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is on the front of the body: the belly, the cheeks, the mouth and the
 * eyes. */
#ifndef SAY_AGAIN_FACE_H
#define SAY_AGAIN_FACE_H

#include "solid.h"

/* A point on the body's surface, `around` from its front (to the right) and
 * at a height, both in the body's own measures */
struct spot body_spot(int around, int height);

void face_draw(const struct paint *body);

#endif
