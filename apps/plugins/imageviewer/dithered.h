/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A 16 bit display shows bands in a smooth sky. A fine pattern hides them. */
#ifndef IMAGEVIEWER_DITHERED_H
#define IMAGEVIEWER_DITHERED_H

#include "lib/pluginlib_bmp.h"

/* The display's pixel for a color of 8 bits a channel at x, y. */
static inline fb_data dithered_pixel(unsigned red, unsigned green, unsigned blue, int x, int y)
{
    int row_pattern = DITHERY(y), pattern = DITHERXDY(x, row_pattern);

    return FB_RGBPACK_LCD((31 * red + (red >> 3) + pattern) >> 8,
                          (63 * green + (green >> 2) + pattern) >> 8,
                          (31 * blue + (blue >> 3) + pattern) >> 8);
}

#endif
