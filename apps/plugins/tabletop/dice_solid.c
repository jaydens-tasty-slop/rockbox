/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dice_solid.h"
#include "lib/tilt/angle.h"

struct point turn_point(const struct turn *turn, struct point p)
{
    int turned[3];

    for (int i = 0; i < 3; i++)
        turned[i] = (turn->row[i][0] * p.x + turn->row[i][1] * p.y +
                     turn->row[i][2] * p.z) / SOLID_UNIT;
    return (struct point){ turned[0], turned[1], turned[2] };
}

/* First `first`, then `second` */
static struct turn turn_both(const struct turn *second,
                             const struct turn *first)
{
    struct turn both;

    for (int i = 0; i < 9; i++) {
        const int *row = second->row[i / 3];
        int column = i % 3;

        both.row[i / 3][column] = (row[0] * first->row[0][column] +
                                   row[1] * first->row[1][column] +
                                   row[2] * first->row[2][column]) /
                                  SOLID_UNIT;
    }
    return both;
}

static struct point cross(struct point a, struct point b)
{
    return (struct point){
        (a.y * b.z - a.z * b.y) / SOLID_UNIT,
        (a.z * b.x - a.x * b.z) / SOLID_UNIT,
        (a.x * b.y - a.y * b.x) / SOLID_UNIT,
    };
}

struct turn turn_to_face(const struct solid_face *face, int spin, int lean,
                         int yaw)
{
    struct point up = face->up, to_viewer = face->normal;
    struct point right = cross(up, to_viewer);
    struct turn upright = { {
        { right.x, right.y, right.z },
        { up.x, up.y, up.z },
        { to_viewer.x, to_viewer.y, to_viewer.z },
    } };
    struct turn in_plane = { {
        { cosine(spin), -sine(spin), 0 },
        { sine(spin), cosine(spin), 0 },
        { 0, 0, SOLID_UNIT },
    } };
    struct turn back = { {
        { SOLID_UNIT, 0, 0 },
        { 0, cosine(lean), sine(lean) },
        { 0, -sine(lean), cosine(lean) },
    } };
    struct turn aside = { {
        { cosine(yaw), 0, sine(yaw) },
        { 0, SOLID_UNIT, 0 },
        { -sine(yaw), 0, cosine(yaw) },
    } };
    struct turn turned = turn_both(&in_plane, &upright);

    turned = turn_both(&back, &turned);
    return turn_both(&aside, &turned);
}

struct turn turn_rolling(const struct turn *end, int x, int y, int angle)
{
    /* the side to the viewer moves along x, y: about the axis -y, x */
    int axis_x = -y, axis_y = x;
    int c = cosine(-angle), s = sine(-angle), rest = SOLID_UNIT - c;
    int xx = axis_x * axis_x / SOLID_UNIT, xy = axis_x * axis_y / SOLID_UNIT;
    int yy = axis_y * axis_y / SOLID_UNIT;
    struct turn about = { {
        { c + xx * rest / SOLID_UNIT, xy * rest / SOLID_UNIT,
          axis_y * s / SOLID_UNIT },
        { xy * rest / SOLID_UNIT, c + yy * rest / SOLID_UNIT,
          -axis_x * s / SOLID_UNIT },
        { -axis_y * s / SOLID_UNIT, axis_x * s / SOLID_UNIT, c },
    } };

    return turn_both(&about, end);
}
