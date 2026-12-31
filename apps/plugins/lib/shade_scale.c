/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
*
* This program is free software; you can redistribute it and/or
* modify it under the terms of the GNU General Public License
* as published by the Free Software Foundation; either version 2
* of the License, or (at your option) any later version.
*
* This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
* KIND, either express or implied.
*
****************************************************************************/

#include "plugin.h"
#include "shade_scale.h"

#define WEIGHTS 8   /* a pixel's share of its first source pixel, in eighths */

static struct {
    int src_width, src_height;
    int x, y, width, height;
    fb_data shades[SHADE_LEVELS + 1];
    uint8_t first[LCD_WIDTH];       /* each column's first source pixel */
    uint8_t share[LCD_WIDTH];       /* and that one's weight */
} scale;

/* the first source pixel that pixel i of size covers, and its weight; the
 * rest is the next one's */
static int source_pixel(int i, int size, int src_size, uint8_t *share)
{
    int first = i * src_size / size;
    int inside = (first + 1) * size - i * src_size; /* of src_size */

    *share = MIN(WEIGHTS, (inside * WEIGHTS + src_size / 2) / src_size);
    return first;
}

void shade_scale_init(int src_width, int src_height,
                      int x, int y, int width, int height)
{
    scale.src_width = src_width;
    scale.src_height = src_height;
    scale.x = x;
    scale.y = y;
    scale.width = width;
    scale.height = height;
    for (int i = 0; i < width; i++)
        scale.first[i] = source_pixel(i, width, src_width, &scale.share[i]);
}

static int mix(int from, int to, int level)
{
    return from + (to - from) * level / SHADE_LEVELS;
}

void shade_scale_colors(const unsigned char fg[3], const unsigned char bg[3])
{
    for (int i = 0; i <= SHADE_LEVELS; i++)
        scale.shades[i] = FB_RGBPACK(mix(bg[0], fg[0], i),
                                     mix(bg[1], fg[1], i),
                                     mix(bg[2], fg[2], i));
}

static void draw_line(int y, const uint8_t *above, const uint8_t *below,
                      int share)
{
    static fb_data line[LCD_WIDTH];
    uint8_t mixed[SHADE_MAX_WIDTH + 1];

    for (int i = 0; i < scale.src_width; i++)
        mixed[i] = above[i] * share + below[i] * (WEIGHTS - share);
    mixed[scale.src_width] = 0;     /* read, but weighs nothing */

    for (int i = 0; i < scale.width; i++)
    {
        const uint8_t *m = mixed + scale.first[i];
        int sum = m[0] * scale.share[i] + m[1] * (WEIGHTS - scale.share[i]);
        line[i] = scale.shades[sum / (WEIGHTS * WEIGHTS)];
    }
    rb->lcd_bitmap(line, scale.x, y, scale.width, 1);
}

void shade_scale_draw(shade_row_fn row)
{
    static uint8_t rows[2][SHADE_MAX_WIDTH];
    int have = -1;      /* rows[have & 1] is source row have, the other the
                         * one below it */

    for (int i = 0; i < scale.height; i++)
    {
        uint8_t share;
        int first = source_pixel(i, scale.height, scale.src_height, &share);
        if (first != have)
        {
            if (have < 0)
                row(first, rows[first & 1]);
            if (first + 1 < scale.src_height)
                row(first + 1, rows[(first + 1) & 1]);
            have = first;
        }
        draw_line(scale.y + i, rows[first & 1], rows[(first + 1) & 1], share);
    }
    rb->lcd_update_rect(scale.x, scale.y, scale.width, scale.height);
}
