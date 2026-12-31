/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Showing any colour with LCD_PALETTE_COLORS: which entry of the palette is
 * nearest, and a mix of them for a picture. For one file each of the core
 * (lcd-palette.c) and of a plugin, with an RGB565 LCD. */
#ifndef PALETTE_MATCH_H
#define PALETTE_MATCH_H

#include "config.h"
#include "lcd.h"
#include "system.h"
#ifdef __ARM_FEATURE_DSP
#include <arm_acle.h>
#endif

#define INDEX_MASK      (LCD_PALETTE_COLORS - 1)

/* The colours a theme leaves open, and those of a theme without a palette.
 * Dark to light, as every palette is kept: DRMODE_COMPLEMENT turns entry i
 * into the i-th from the other end. */
static const uint32_t default_palette[LCD_PALETTE_COLORS] =
{
#if LCD_PALETTE_COLORS == 4
    0x000000, 0x555555, 0xaaaaaa, 0xffffff,
#elif LCD_PALETTE_COLORS == 8
    0x000000, 0x20409c, 0x9c2020, 0x208048,
    0x808080, 0xe09820, 0x68c0f0, 0xffffff,
#elif LCD_PALETTE_COLORS == 16
    0x000000, 0x202028, 0x203070, 0x702020, 0x404048, 0x205030, 0x9c30a0,
    0x3060d0, 0xd03030, 0x808088, 0x309c48, 0xe08820, 0x50b0e8, 0xc0c0c0,
    0xf0d850, 0xffffff,
#else
    0x000000, 0x181820, 0x101848, 0x481018, 0x303038, 0x143c20, 0x203480,
    0x5c1c70, 0x602c14, 0x841c24, 0x484850, 0x2850b8, 0x1c6438, 0x9c30a0,
    0xc82c30, 0x686870, 0x8c5c28, 0x3878e8, 0x1c8c94, 0x309c48, 0xe85890,
    0x888890, 0xe87820, 0x50a8f0, 0xa8a8b0, 0x70c850, 0xd8a878, 0x70d8e0,
    0xc8c8d0, 0xf8d040, 0xe8e8ec, 0xffffff,
#endif
};

/* the palette in the LCD's own pixel format */
static fb_data palette[LCD_PALETTE_COLORS] IBSS_ATTR;

/* The nearest entry for every RGB444 colour. MATCHES marks a colour that is
 * (nearly) an entry already, which dithering leaves alone. */
#define MATCHES 0x80
static unsigned char nearest[1 << 12];

#if LCD_PIXELFORMAT == RGB565SWAPPED
#define NATIVE_TO_565(c)    swap16(c)
#else
#define NATIVE_TO_565(c)    (c)
#endif

/* RGB565 to its place in nearest[] */
static FORCE_INLINE unsigned rgb444(unsigned c565)
{
    return ((c565 >> 4) & 0xf00) | ((c565 >> 3) & 0x0f0) | ((c565 >> 1) & 0xf);
}

static int luminance(unsigned color)
{
    return RGB_UNPACK_RED(color) * 77 + RGB_UNPACK_GREEN(color) * 150 +
           RGB_UNPACK_BLUE(color) * 29;
}

struct channels { short r, g, b; };

/* How different two colours look, roughly: what each channel's difference
 * adds. */
#define SQUARE(d)       ((d) * (d))
#define RED_APART(d)    (2 * SQUARE(d))
#define GREEN_APART(d)  (4 * SQUARE(d))
#define BLUE_APART(d)   (3 * SQUARE(d))
#define LOOKS_THE_SAME  (9 * SQUARE(10))

/* For a grey, another tint counts as well: its soft edges must not come out
 * pink because that is as light. Grey is what has its channels no further
 * apart than GREY_STEPS, of 16. */
#define TINT_WEIGHT     4
#define GREY_STEPS      2

static int distance(unsigned color, unsigned rgb888)
{
    return RED_APART((int)(rgb888 >> 16) - (int)RGB_UNPACK_RED(color)) +
           GREEN_APART((int)(rgb888 >> 8 & 0xff) -
                       (int)RGB_UNPACK_GREEN(color)) +
           BLUE_APART((int)(rgb888 & 0xff) - (int)RGB_UNPACK_BLUE(color));
}

/* Fill palette[count..] with default colours, each time the one furthest
 * from what is there */
static void add_default_colors(int count)
{
    int apart[LCD_PALETTE_COLORS];      /* from the nearest entry */

    if (count == LCD_PALETTE_COLORS)
        return;
    for (int i = 0; i < LCD_PALETTE_COLORS; i++)
        apart[i] = INT_MAX;
    for (int entry = 0; ; entry++)
    {
        int best = LCD_PALETTE_COLORS - 1;
        if (entry >= count)
        {
            for (int i = best - 1; i >= 0; i--)
                if (apart[i] > apart[best])
                    best = i;
            const uint32_t c = default_palette[best];
            palette[entry] = FB_RGBPACK(c >> 16, (c >> 8) & 0xff, c & 0xff);
        }
        if (entry == LCD_PALETTE_COLORS - 1)
            return;
        const unsigned color = FB_UNPACK_SCALAR_LCD(palette[entry]);
        for (int i = 0; i < LCD_PALETTE_COLORS; i++)
            apart[i] = MIN(apart[i], distance(color, default_palette[i]));
    }
}

/* Fill nearest[]: 4096 colours against every entry. From flash without a
 * cache this took more than a second. */
static NO_INLINE void ICODE_ATTR find_nearest(const struct channels *entries)
{
    unsigned char *row = nearest;       /* the 16 blues of a red and green */
    int from = 0, to = 16, tint = 0;    /* its blues to look at, and how */

    for (int rg = 0; rg < 1 << 8; )
    {
        const int red = rg >> 4, green = rg & 15;
        int least[16];
        /* What all of least[] is within. The entry of the row before is a
         * good guess: it goes first, and most others are too far then. */
        int most = INT_MAX;
        int i = row[rg ? from - 16 * !tint : 0] & INDEX_MASK;
        for (int b = from; b < to; b++)
            least[b] = INT_MAX;
        for (int n = 0; n < LCD_PALETTE_COLORS; n++, i++)
        {
            const struct channels *e = &entries[i &= LCD_PALETTE_COLORS - 1];
            const int r = red * 17 - e->r, g = green * 17 - e->g;
            int d = RED_APART(r) + GREEN_APART(g) + tint * SQUARE(r - g);
            if (d >= most)
                continue;
#define ADDED_BY(b)     (BLUE_APART(b) + tint * SQUARE((b) - g))
            const int first = from * 17 - e->b, last = (to - 1) * 17 - e->b;
            most = MIN(most, d + MAX(ADDED_BY(first), ADDED_BY(last)));
            d += ADDED_BY(first);
            /* the next blue's distance by its difference from this one's */
            int step = 17 * ((3 + tint) * (2 * first + 17) - 2 * tint * g);
#undef ADDED_BY
            for (int b = from; b < to; b++)
            {
                if (d < least[b])
                {
                    least[b] = d;
                    row[b] = d < LOOKS_THE_SAME ? i | MATCHES : i;
                }
                d += step;
                step += 2 * (3 + tint) * SQUARE(17);
            }
        }
        if (!tint && red - green <= GREY_STEPS && green - red <= GREY_STEPS)
        {                               /* once more for the greys in it */
            from = MAX(MAX(red, green) - GREY_STEPS, 0);
            to = MIN(MIN(red, green) + GREY_STEPS + 1, 16);
            tint = TINT_WEIGHT;
        }
        else
        {
            from = 0;
            to = 16;
            tint = 0;
            row += 16;
            rg++;
        }
    }
}

static void sort_palette(void)          /* dark to light */
{
    int light[LCD_PALETTE_COLORS];

    for (int i = 0; i < LCD_PALETTE_COLORS; i++)
    {
        const fb_data color = palette[i];
        const int l = luminance(FB_UNPACK_SCALAR_LCD(color));
        int j = i;
        for (; j > 0 && light[j - 1] > l; j--)
        {
            light[j] = light[j - 1];
            palette[j] = palette[j - 1];
        }
        light[j] = l;
        palette[j] = color;
    }
}

/* Everything that is made from palette[] */
static void palette_changed(void)
{
    struct channels entries[LCD_PALETTE_COLORS];

    for (int i = 0; i < LCD_PALETTE_COLORS; i++)
    {
        const unsigned color = FB_UNPACK_SCALAR_LCD(palette[i]);
        entries[i] = (struct channels){ RGB_UNPACK_RED(color),
                                        RGB_UNPACK_GREEN(color),
                                        RGB_UNPACK_BLUE(color) };
    }
    find_nearest(entries);
    /* an entry is itself, whatever else is near */
    for (int i = LCD_PALETTE_COLORS - 1; i >= 0; i--)
        nearest[rgb444(NATIVE_TO_565(palette[i]))] = i | MATCHES;
}

/* COLORS: the most important first. Those that look alike take one entry;
 * what is past the last entry is dropped, and the default palette fills the
 * rest. false: it is the palette that was there. */
static bool set_palette(const fb_data *colors, int count)
{
    fb_data old[LCD_PALETTE_COLORS];
    unsigned short cells[LCD_PALETTE_COLORS];   /* rgb444() of palette[] */
    int used = 0;
    memcpy(old, palette, sizeof old);
    for (int i = 0; i < count && used < LCD_PALETTE_COLORS; i++)
    {
        /* nearest[] tells RGB444 colours apart, no finer */
        const unsigned c = rgb444(NATIVE_TO_565(colors[i]) & 0xffff);
        int j = 0;
        while (j < used && cells[j] != c)
            j++;
        if (j == used)
        {
            cells[used] = c;
            palette[used++] = colors[i];
        }
    }
    add_default_colors(used);
    sort_palette();

    if (!memcmp(old, palette, sizeof old))
        return false;
    palette_changed();
    return true;
}

/* An RGB565 colour made lighter or darker by offset, as 0xRRGGBB. Each
 * channel stops at 0 and 255. */
static FORCE_INLINE uint32_t with_offset(unsigned c565, int offset)
{
    const uint32_t c = (c565 & 0xf800) << 8 | (c565 & 0x07e0) << 5 |
                       (c565 & 0x001f) << 3;
#ifdef __ARM_FEATURE_DSP                /* the three at once */
    return __uqsub8(__uqadd8(c, MAX(offset, 0) * 0x010101),
                    MAX(-offset, 0) * 0x010101);
#else
    const int r = (int)(c >> 16) + offset, g = (int)(c >> 8 & 0xff) + offset,
              b = (int)(c & 0xff) + offset;
    return MIN(MAX(r, 0), 255) << 16 | MIN(MAX(g, 0), 255) << 8 |
           MIN(MAX(b, 0), 255);
#endif
}

/* The pattern: how much lighter a pixel gets by its place on the screen */
static FORCE_INLINE int dither_offset(int x, int y)
{
    static const signed char bayer[4][4] ICONST_ATTR =
    {
        { -8,  0, -6,  2 }, {  4, -4,  6, -2 },
        { -5,  3, -7,  1 }, {  7, -1,  5, -3 },
    };
#if LCD_PALETTE_COLORS == 32
    return bayer[y & 3][x & 3] * 3;
#elif LCD_PALETTE_COLORS == 16
    return bayer[y & 3][x & 3] * 4;
#else
    return bayer[y & 3][x & 3] * 8;
#endif
}

/* the entry for a pixel of a dithered picture, with its dither_offset() */
static FORCE_INLINE unsigned dithered_index(unsigned color, int offset)
{
    const unsigned c = NATIVE_TO_565(color) & 0xffff;
    const unsigned found = nearest[rgb444(c)];
    if (found & MATCHES)
        return found & INDEX_MASK;
    const uint32_t moved = with_offset(c, offset);
    return nearest[(moved >> 12 & 0xf00) | (moved >> 8 & 0xf0) |
                   (moved >> 4 & 0xf)] & INDEX_MASK;
}

#endif
