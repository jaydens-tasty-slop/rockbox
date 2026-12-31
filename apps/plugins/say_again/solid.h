/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Solid shapes, softly shaded and with an outline: a small 3D renderer for
 * things that are round about an axis, as turned on a lathe.
 *
 * A solid is given by the rings of its outline from bottom to top. Between
 * them it is made of triangles. Whatever is drawn later covers what is there:
 * within a solid the triangles that face away are left out, and the caller
 * draws the solids from the farthest to the nearest. */
#ifndef SAY_AGAIN_SOLID_H
#define SAY_AGAIN_SOLID_H

#include "space.h"

#define MAX_RINGS    14
#define MAX_SEGMENTS 18

struct ring { short height, radius; };

struct solid {
    const struct ring *rings;
    unsigned char ring_count, segments;
    unsigned char throat;       /* open at the last ring: from there one looks
                                 * down to this one. 0: closed. */
};

/* From the side in the shade to the one in the light */
struct paint {
    ui_color shade, base, shine;
    ui_color ink;               /* the outline */
    ui_color throat, rim;       /* the inside of an open solid */
};

/* `flare`: how much wider the last ring is than given, in percent; those
 * below it by less */
void solid_draw(const struct solid *solid, const struct place *place,
                const struct paint *paint, int flare);
/* The part of the screen it touches */
struct rect solid_bounds(const struct solid *solid, const struct place *place,
                         int flare);
/* An outline's thickness, 1/16 px */
int ink_thickness(void);

#endif
