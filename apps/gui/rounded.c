/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox contributors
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
#include <string.h>
#include "config.h"
#include "lcd.h"
#include "system.h"
#include "rounded.h"

#define MAX_RADIUS 32

/* The top left corner's coverage as the LCD's 4-bit alpha (two pixels a
 * byte, even column in the low nibble, 0 = opaque), 4x4 samples a pixel */
static void corner_mask(unsigned char *mask, int r)
{
    int stride = (r + 1) / 2;
    memset(mask, 0, stride * r);
    for (int py = 0; py < r; py++)
    {
        for (int px = 0; px < r; px++)
        {
            /* Every sample lies right of and below the arc's centre (dx, dy
             * > 0): the farthest one inside covers the pixel, the nearest
             * one outside leaves it bare. Only pixels the arc crosses are
             * sampled (a redraw computed 16 r^2 samples per corner). */
            int far_x = (r - px) * 8 - 1, far_y = (r - py) * 8 - 1;
            int inside;
            if (far_x * far_x + far_y * far_y <= r * r * 64)
                inside = 16;
            else if ((far_x - 6) * (far_x - 6) + (far_y - 6) * (far_y - 6) > r * r * 64)
                inside = 0;
            else
            {
                inside = 0;
                for (int sy = 0; sy < 4; sy++)
                {
                    for (int sx = 0; sx < 4; sx++)
                    {
                        /* sample position, in 1/8 px, from the arc's centre */
                        int dx = far_x - sx * 2;
                        int dy = far_y - sy * 2;
                        if (dx * dx + dy * dy <= r * r * 64)
                            inside++;
                    }
                }
            }
            int a = 15 - (inside * 15 + 8) / 16;     /* negated alpha */
            mask[py * stride + px / 2] |= (px & 1) ? (a << 4) : a;
        }
    }
}

static void mirror_columns(unsigned char *mask, int r)
{
    for (int y = 0; y < r; y++, mask += (r + 1) / 2)
    {
        for (int l = 0, m = r - 1; l < m; l++, m--)
        {
            const int ls = (l & 1) * 4, ms = (m & 1) * 4;
            const int diff = ((mask[l / 2] >> ls) ^ (mask[m / 2] >> ms)) & 0xf;
            mask[l / 2] ^= diff << ls;
            mask[m / 2] ^= diff << ms;
        }
    }
}

static void mirror_rows(unsigned char *mask, int r)
{
    const int stride = (r + 1) / 2;
    unsigned char *top = mask, *bottom = mask + (r - 1) * stride;
    for (; top < bottom; top += stride, bottom -= stride)
    {
        for (int i = 0; i < stride; i++)
        {
            unsigned char b = top[i];
            top[i] = bottom[i];
            bottom[i] = b;
        }
    }
}

int rounded_radius(int r, int w, int h)
{
    return MAX(MIN(MIN(r, MIN(w, h) / 2), MAX_RADIUS), 0);
}

void fill_rounded_rect(struct viewport *vp, int x, int y, int w, int h,
                       int r, unsigned colour, bool over_bg)
{
    static unsigned char mask[((MAX_RADIUS + 1) / 2) * MAX_RADIUS];
    static int mask_r;                  /* the radius it holds */
    unsigned fg = vp->fg_pattern;
    int mode = vp->drawmode;

    r = rounded_radius(r, w, h);
    vp->fg_pattern = colour;
    vp->drawmode = DRMODE_FG;
    lcd_fillrect(x, y + r, w, h - 2 * r);
    lcd_fillrect(x + r, y, w - 2 * r, r);
    lcd_fillrect(x + r, y + h - r, w - 2 * r, r);
    if (r > 0)
    {
        int stride = ((r + 1) / 2) * 2;     /* in pixels */
        /* The shape is worked out once a radius, each next corner is its
         * mirror image: top left, top right, bottom right, bottom left */
        if (mask_r != r)
            corner_mask(mask, r);
        mask_r = r;
        for (int c = 0; c < 4; c++)
        {
            int fx = c == 1 || c == 2, fy = c >= 2;
            if (c == 2)
                mirror_rows(mask, r);
            else if (c)
                mirror_columns(mask, r);
            if (over_bg)
            {
                /* what's behind the corner: the backdrop where there is
                 * one (a fade, a picture), else the background colour */
                vp->drawmode = DRMODE_SOLID | DRMODE_INVERSEVID;
                lcd_fillrect(fx ? x + w - r : x, fy ? y + h - r : y, r, r);
                vp->drawmode = DRMODE_FG;
            }
            lcd_alpha_bitmap_part(mask, 0, 0, stride,
                                  fx ? x + w - r : x, fy ? y + h - r : y, r, r);
        }
        mirror_rows(mask, r);           /* top left again */
    }
    vp->fg_pattern = fg;
    vp->drawmode = mode;
}

void dim_viewport(struct viewport *vp, int level)
{
    static unsigned char mask[8 * 16];
    unsigned fg = vp->fg_pattern;
    int mode = vp->drawmode;
    int a = 15 - MIN(MAX(level, 0), 15);
    memset(mask, a | (a << 4), sizeof(mask));
    vp->fg_pattern = LCD_BLACK;
    vp->drawmode = DRMODE_FG;
    for (int ty = 0; ty < vp->height; ty += 16)
        for (int tx = 0; tx < vp->width; tx += 16)
            lcd_alpha_bitmap_part(mask, 0, 0, 16, tx, ty,
                                  MIN(16, vp->width - tx), MIN(16, vp->height - ty));
    vp->fg_pattern = fg;
    vp->drawmode = mode;
}

unsigned mix_native(unsigned c1, unsigned c2, int frac)
{
    int r = RGB_UNPACK_RED(c1), g = RGB_UNPACK_GREEN(c1), b = RGB_UNPACK_BLUE(c1);
    r += (RGB_UNPACK_RED(c2) - r) * frac / 256;
    g += (RGB_UNPACK_GREEN(c2) - g) * frac / 256;
    b += (RGB_UNPACK_BLUE(c2) - b) * frac / 256;
    return LCD_RGBPACK(r, g, b);
}

unsigned text_on_native(unsigned colour)
{
    int y = RGB_UNPACK_RED(colour) * 299 + RGB_UNPACK_GREEN(colour) * 587 +
            RGB_UNPACK_BLUE(colour) * 114;
    return y > 160 * 1000 ? LCD_BLACK : LCD_WHITE;
}
