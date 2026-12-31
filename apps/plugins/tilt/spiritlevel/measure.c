/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include "measure.h"
#include "lib/tilt/angle.h"

/* Flat from here on, and standing below: in between it stays as it was */
#define SURELY_FLAT     800
#define SURELY_STANDING 600

#define MAX_SLOPE 9999

static enum pose pose_of(int right, int down, int into, enum pose was)
{
    if (abs(into) > SURELY_FLAT ||
        (abs(into) > SURELY_STANDING && was == LIES_FLAT))
        return LIES_FLAT;
    return abs(down) >= abs(right) ? STANDS : ON_ITS_SIDE;
}

struct reading measure(int right, int down, int into, struct offset offset,
                       enum pose was)
{
    struct reading reading = { .pose = pose_of(right, down, into, was) };

    switch (reading.pose) {
    case LIES_FLAT:
        reading.x = to_polar(abs(into), right).angle - offset.x;
        reading.y = to_polar(abs(into), down).angle - offset.y;
        break;
    case STANDS:
        reading.x = to_polar(abs(down), right).angle;
        break;
    case ON_ITS_SIDE:
        reading.y = to_polar(abs(right), down).angle;
        break;
    }
    reading.total = to_polar(reading.x, reading.y).length;
    return reading;
}

struct offset offset_from(struct reading one, struct reading turned)
{
    return (struct offset){ (one.x + turned.x) / 2, (one.y + turned.y) / 2 };
}

int slope_of(int angle)
{
    int level = cosine(angle);

    if (level <= 0)
        return MAX_SLOPE;
    return smaller(abs(sine(angle)) * 1000 / level, MAX_SLOPE);
}
