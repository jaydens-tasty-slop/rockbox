/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Checks Spirit Level's sums against floating point on a PC. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../spiritlevel/measure.h"
#include "lib/tilt/angle.h"

#define RADIANS (3.14159265358979 / 18000)

int main(void)
{
    double worst = 0, worst_slope = 0, worst_calibrated = 0;
    const struct offset none = { 0, 0 };

    /* flat, tilted to the right and towards the user */
    for (int x = -2500; x <= 2500; x += 50)
        for (int y = -2500; y <= 2500; y += 50) {
            double tx = tan(x * RADIANS), ty = tan(y * RADIANS);
            double g = 1000 / sqrt(tx * tx + ty * ty + 1);
            struct reading r = measure(lrint(tx * g), lrint(ty * g), lrint(g),
                                       none, LIES_FLAT);

            worst = fmax(worst, fmax(abs(r.x - x), abs(r.y - y)));
        }
    /* on its lower edge, and on a side */
    for (int angle = -4000; angle <= 4000; angle += 10) {
        int along = lrint(1000 * sin(angle * RADIANS));
        int down = lrint(1000 * cos(angle * RADIANS));
        struct reading stands = measure(along, down, 30, none, STANDS);
        struct reading side = measure(-down, along, -30, none, STANDS);

        if (stands.pose != STANDS || side.pose != ON_ITS_SIDE)
            return printf("wrong pose at %d\n", angle), 1;
        worst = fmax(worst, fmax(abs(stands.x - angle),
                                 abs(side.y - angle)));
        worst_slope = fmax(worst_slope, fabs(slope_of(angle) -
                                             fabs(1000 * tan(angle * RADIANS))));
    }
    /* a sensor that is wrong by 1.7 and -0.9 degrees, on a sloping table */
    for (int slope = -300; slope <= 300; slope += 20) {
        struct reading one = { LIES_FLAT, 170 + slope, -90 - slope / 2, 0 };
        struct reading two = { LIES_FLAT, 170 - slope, -90 + slope / 2, 0 };
        struct offset o = offset_from(one, two);

        worst_calibrated = fmax(worst_calibrated, abs(o.x - 170) +
                                                  abs(o.y + 90));
    }
    printf("angles right to %.2f degrees (a sensor's step is 0.06), slopes "
           "to %.1f mm/m, offsets to %.2f degrees\n", worst / 100,
           worst_slope, worst_calibrated / 100);
    return worst > 10 || worst_slope > 5 || worst_calibrated > 1;
}
