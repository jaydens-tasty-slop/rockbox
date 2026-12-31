/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The dice as solids: their corners and faces, and how they are turned.
 * Plain C, no drawing. Lengths are in thousandths of the distance from the
 * middle to the farthest corner; x to the right, y up, z to the viewer. */
#ifndef DICE_SOLID_H
#define DICE_SOLID_H

#define SOLID_UNIT 1000

enum solid_shape {
    SOLID_TETRAHEDRON, SOLID_CUBE, SOLID_OCTAHEDRON, SOLID_TRAPEZOHEDRON,
    SOLID_DODECAHEDRON, SOLID_ICOSAHEDRON, SOLID_COUNT
};

#define MAX_FACE_CORNERS  5
#define MAX_SOLID_CORNERS 20

struct point { short x, y, z; };

struct solid_face {
    unsigned char corner_count, corners[MAX_FACE_CORNERS];
    struct point normal;
    struct point up, middle;    /* of the number on it */
};

struct solid {
    const struct point *corners;
    const struct solid_face *faces;     /* face n - 1 has the number n */
    unsigned char corner_count, face_count;
    short number_height;
};

extern const struct solid solids[SOLID_COUNT];

/* A turn about the middle, as a matrix in thousandths */
struct turn { int row[3][3]; };

struct point turn_point(const struct turn *turn, struct point p);

/* `face` to the viewer with its number upright, then turned a little in the
 * plane of the screen by `spin`, and leant back and to the side so that
 * other faces show too. Angles as in angle.h. */
struct turn turn_to_face(const struct solid_face *face, int spin, int lean,
                         int yaw);

/* The same, still `angle` short of there: it rolls along the direction
 * x, y of the screen (its length SOLID_UNIT) */
struct turn turn_rolling(const struct turn *end, int x, int y, int angle);

#endif
