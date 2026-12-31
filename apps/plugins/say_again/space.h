/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The geometry of the small world the character stands in.
 *
 * x is to the right, y up and z towards the viewer, in units of which the
 * character is about 1400 tall. Its feet stand at 0, 0, 0. Angles are in
 * 1/256 degrees. */
#ifndef SAY_AGAIN_SPACE_H
#define SAY_AGAIN_SPACE_H

#include "lib/ui/ui.h"

#define UNIT_BITS   14
#define UNIT_LENGTH (1 << UNIT_BITS)    /* a direction's length */
#define NATURAL_SIZE 1024
#define DEGREES(degrees) ((degrees) * 256)

struct vector { int x, y, z; };
struct spot { int x, y; };              /* on the screen, 1/16 px */

/* Where a thing is and how it is turned: the directions of its own axes */
struct place {
    struct vector origin;
    struct vector right, up, front;
    int wide, tall;                     /* stretched so much, 1/NATURAL_SIZE */
};

/* sine() times UNIT_LENGTH */
int sine(int angle);
int cosine(int angle);

/* Turn two axes of a place in the plane they span: the first moves towards
 * the second. swing(&p.up, &p.right, a) leans a thing over to the right. */
void swing(struct vector *axis, struct vector *towards, int angle);
int along(struct vector a, struct vector b);    /* UNIT_LENGTH: the same way */

/* A point of a thing, given in its own axes */
struct vector place_point(const struct place *place, int x, int y, int z);

/* The viewer: `ground` is where 0, 0, 0 is seen, `pixels` the size of 1000
 * units */
void camera_set(struct spot ground, int pixels);
struct spot camera_spot(struct vector point);
/* A length near the character, in 1/16 px */
int camera_length(int units);
/* The place of a thing at 0, 0, 0, seen from a little above */
struct place camera_floor(void);

#endif
