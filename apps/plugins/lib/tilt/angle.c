/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdbool.h>
#include "angle.h"

/* CORDIC: turn by the angles whose tangents are 1, 1/2, 1/4... towards the x
 * axis and add up the turns. Each turn makes the vector a little longer, all
 * together by 1.6468. In thousandths of a degree. */
static const int turns[] = {
    45000, 26565, 14036, 7125, 3576, 1790, 895, 448, 224, 112, 56, 28, 14, 7,
};

#define EXTRA_BITS 10           /* so that small vectors turn as exactly */
#define STRETCH    1686         /* 1.6468 in 1/1024 */

struct polar to_polar(int x, int y)
{
    int angle = 0;

    if (x < 0) {                /* the other half: turn it by 180 degrees */
        angle = y < 0 ? -180000 : 180000;
        x = -x;
        y = -y;
    }
    x *= 1 << EXTRA_BITS;
    y *= 1 << EXTRA_BITS;
    for (int i = 0; i < COUNT(turns); i++) {
        int across = x >> i, up = y >> i;
        bool above = y > 0;

        x += above ? up : -up;
        y -= above ? across : -across;
        angle += above ? turns[i] : -turns[i];
    }
    return (struct polar){
        .angle = wrap_angle(angle / 10),
        .length = (int)(((long long)x << 10) / STRETCH) >> EXTRA_BITS,
    };
}

int wrap_angle(int angle)
{
    while (angle > DEGREES(180))
        angle -= DEGREES(360);
    while (angle < -DEGREES(180))
        angle += DEGREES(360);
    return angle;
}

/* Bhaskara's approximation, right to 4 thousandths */
int sine(int angle)
{
    int tenths, product;
    bool negative;

    angle = wrap_angle(angle);
    negative = angle < 0;
    tenths = (negative ? -angle : angle) / 10;
    product = tenths * (1800 - tenths) / 100;
    product = 4000 * product / (40500 - product);
    return negative ? -product : product;
}

int cosine(int angle)
{
    return sine(angle + DEGREES(90));
}

int random_below(unsigned *state, int limit)
{
    *state = *state * 1103515245u + 12345;
    return (*state >> 16) % limit;
}
