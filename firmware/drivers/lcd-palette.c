/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2005 by Dave Chapman
 * Copyright (C) 2009 by Karl Kurbjun
 * Copyright (C) 2026 Jayden Milne
 *
 * Partly from lcd-16bit-common.c and lcd-24bit.c.
 *
 * Colour LCD with a palette framebuffer (HAVE_LCD_PALETTE)
 *
 * The LCD API stays 16-bit colour: bitmaps, viewport colours and plugins
 * use RGB565. Only the framebuffer differs: LCD_PALETTE_BPP bits a pixel,
 * packed from each byte's lowest bit on, every row starting on a byte.
 * Each colour drawn becomes the nearest of LCD_PALETTE_COLORS colours; the
 * target's LCD update turns the pixels back into RGB565 with
 * lcd_read_row().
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

#include "config.h"

#include "cpu.h"
#include "lcd.h"
#include "kernel.h"
#include "thread.h"
#include "string-extra.h" /* mem*() */
#include "file.h"
#include "debug.h"
#include "system.h"
#include "font.h"
#include "rbunicode.h"
#include "bidi.h"
#include "scroll_engine.h"
#include "palette-match.h"

#if LCD_PIXELFORMAT != RGB565 && LCD_PIXELFORMAT != RGB565SWAPPED
#error "the palette framebuffer needs a 16-bit colour LCD API"
#endif

#define BPP             LCD_PALETTE_BPP

static void lcd_alpha_bitmap_part_mix(const fb_data *image,
                                      const unsigned char *alpha, int src_x,
                                      int src_y, int x, int y,
                                      int width, int height,
                                      int stride_image, int stride_alpha);
static void plot_pixel(int x, int y);

#include "lcd-color-common.c"
#include "lcd-bitmap-common.c"

/*** colours ***/

static bool dither;
static bool steps_valid;    /* lcd_alpha_bitmap_part_mix()'s blends */

static FORCE_INLINE unsigned index_of(unsigned color)
{
    return nearest[rgb444(NATIVE_TO_565(color) & 0xffff)] & INDEX_MASK;
}

/* What is on the screen has to be drawn again */
void lcd_set_palette(const fb_data *colors, int count)
{
    if (set_palette(colors, count))
        steps_valid = false;
}

void lcd_save_palette(fb_data *entries)
{
    memcpy(entries, palette, sizeof palette);
}

void lcd_restore_palette(const fb_data *entries)
{
    if (!memcmp(entries, palette, sizeof palette))
        return;
    memcpy(palette, entries, sizeof palette);
    palette_changed();
    steps_valid = false;
}

/* Whether lcd_bitmap() and lcd_bitmap_part() mix the palette's colours for
 * those it lacks: for photos. Off, each pixel takes the nearest colour. */
bool lcd_set_dither(bool on)
{
    bool old = dither;
    dither = on;
    return old;
}

/* ALPHA: 0 (all C2) to 15 (all C1), native colours in, the entry out */
static FORCE_INLINE unsigned blended_index(unsigned c1, unsigned c2, unsigned alpha)
{
    alpha += alpha >> 3;
    c1 = NATIVE_TO_565(c1) & 0xffff;
    c2 = NATIVE_TO_565(c2) & 0xffff;
    c1 = (c1 | (c1 << 16)) & 0x07e0f81f;
    c2 = (c2 | (c2 << 16)) & 0x07e0f81f;
    unsigned mix = ((c1 * alpha + c2 * (16 - alpha)) >> 4) & 0x07e0f81f;
    mix |= mix >> 16;
    return nearest[rgb444(mix & 0xffff)] & INDEX_MASK;
}

/*** packed pixels ***/

/* What runs for each pixel is inlined into functions in IRAM: where flash
 * has no cache, one call into it costs more than the pixel */
#if 8 % BPP == 0
static FORCE_INLINE unsigned get_index(const unsigned char *row, unsigned x)
{
    return row[x * BPP / 8] >> (x * BPP % 8) & INDEX_MASK;
}

static FORCE_INLINE void put_index(unsigned char *row, unsigned x,
                                   unsigned index)
{
    unsigned char *p = row + x * BPP / 8;
    const unsigned shift = x * BPP % 8;
    *p = (*p & ~(INDEX_MASK << shift)) | index << shift;
}
#else
/* a pixel may lie across two bytes: it is read and written as both */
struct two_bytes { uint16_t bits; } __attribute__((packed));

static FORCE_INLINE unsigned get_index(const unsigned char *row, unsigned x)
{
    const unsigned bit = x * BPP;
    return (letoh16(((const struct two_bytes *)(row + bit / 8))->bits)
            >> (bit % 8)) & INDEX_MASK;
}

static FORCE_INLINE void put_index(unsigned char *row, unsigned x,
                                   unsigned index)
{
    const unsigned bit = x * BPP;
    struct two_bytes *p = (struct two_bytes *)(row + bit / 8);
    const unsigned bits = letoh16(p->bits) & ~(INDEX_MASK << (bit % 8));
    p->bits = htole16(bits | index << (bit % 8));
}
#endif

static inline unsigned char *row_address(const struct viewport *vp, int y)
{
    return (unsigned char *)vp->buffer->data + y * vp->buffer->stride;
}

/* A run of pixels is the single ones up to a multiple of 8, whole bytes
 * (BPP of them for each 8 pixels), and the single ones left */
struct run { int first, head_end, tail, last; };

static FORCE_INLINE struct run split_run(int x, int width)
{
    struct run r = { x, ALIGN_UP(x, 8), ALIGN_DOWN(x + width, 8), x + width };
    if (r.head_end >= r.tail)
        r.head_end = r.tail = r.last;
    return r;
}

static FORCE_INLINE int whole_bytes(const struct run *r)
{
    return (r->tail - r->head_end) / 8 * BPP;
}

static NO_INLINE void ICODE_ATTR fill_rows(
    unsigned char *row, int stride, int x, int width, int height,
    unsigned index)
{
    const struct run r = split_run(x, width);
    const int start = r.head_end * BPP / 8, bytes = whole_bytes(&r);

#if 8 % BPP
    const unsigned char *first = row + start;
    for (int i = 0; i < MIN(bytes, BPP) * 8 / BPP; i++)
        put_index(row, r.head_end + i, index);
    for (int done = BPP; done < bytes; done *= 2)
        memcpy(row + start + done, first, MIN(done, bytes - done));
#endif

    for (; height > 0; height--, row += stride)
    {
        for (int i = r.first; i < r.head_end; i++)
            put_index(row, i, index);
#if 8 % BPP
        if (bytes && row + start != first)
            memcpy(row + start, first, bytes);
#else
        memset(row + start, index * (0xff / INDEX_MASK), bytes);
#endif
        for (int i = r.tail; i < r.last; i++)
            put_index(row, i, index);
    }
}

static NO_INLINE void ICODE_ATTR copy_run(
    unsigned char *dst, const unsigned char *src, int x, int width)
{
    const struct run r = split_run(x, width);
    for (int i = r.first; i < r.head_end; i++)
        put_index(dst, i, get_index(src, i));
    memcpy(dst + r.head_end * BPP / 8, src + r.head_end * BPP / 8,
           whole_bytes(&r));
    for (int i = r.tail; i < r.last; i++)
        put_index(dst, i, get_index(src, i));
}

static NO_INLINE void ICODE_ATTR flip_run(unsigned char *row, int x, int width)
{
    const struct run r = split_run(x, width);
    for (int i = r.first; i < r.head_end; i++)
        put_index(row, i, get_index(row, i) ^ INDEX_MASK);
    unsigned char *p = row + r.head_end * BPP / 8;
    for (int n = whole_bytes(&r); n > 0; n--)
        *p++ ^= 0xff;
    for (int i = r.tail; i < r.last; i++)
        put_index(row, i, get_index(row, i) ^ INDEX_MASK);
}

/* Pixels [x, x + width) of row y of the screen as the LCD takes them.
 * Quickest from a multiple of 8. */
void ICODE_ATTR lcd_read_row(int x, int y, int width, fb_data *out)
{
    const unsigned char *row =
        (unsigned char *)lcd_framebuffer_default.data + y * LCD_FBWIDTH;

    for (; width > 0 && (x % 8 || width < 8); width--)
        *out++ = palette[get_index(row, x++)];

    const unsigned char *p = row + x * BPP / 8;
    for (; width >= 8; width -= 8, x += 8)
    {
        uint32_t bits = load_le32(p);
#if BPP == 5 || BPP == 3
        /* 6 pixels (or 8) from 32 bits, the rest from the last byte */
        for (int i = 0; i < 6; i++, bits >>= BPP)
            *out++ = palette[bits & INDEX_MASK];
        bits = (bits | (uint32_t)p[BPP - 1] << (8 * (BPP - 1) - 6 * BPP));
        for (int i = 0; i < 2; i++, bits >>= BPP)
            *out++ = palette[bits & INDEX_MASK];
#else
        for (int i = 0; i < 8; i++, bits >>= BPP)
            *out++ = palette[bits & INDEX_MASK];
#endif
        p += BPP;
    }
    for (; width > 0; width--)
        *out++ = palette[get_index(row, x++)];
}

/*** drawing functions ***/

/* What a fill does in the viewport's drawmode, and its colour */
static enum fill_opt fill_option(const struct viewport *vp, unsigned *color)
{
    if (vp->drawmode & DRMODE_INVERSEVID)
    {
        *color = vp->bg_pattern;
        if (vp->drawmode & DRMODE_BG)
            return lcd_backdrop ? OPT_COPY : OPT_SET;
    }
    else
    {
        *color = vp->fg_pattern;
        if (vp->drawmode & DRMODE_FG)
            return OPT_SET;
    }
    return OPT_NONE;
}

/* a rectangle in screen coordinates, clipped */
static void fill_clipped(struct viewport *vp, int x, int y, int width,
                         int height)
{
    unsigned color;
    const enum fill_opt option = fill_option(vp, &color);
    const int stride = vp->buffer->stride;
    unsigned char *row = row_address(vp, y);

    if (option == OPT_SET)
        fill_rows(row, stride, x, width, height, index_of(color));
    else if (option == OPT_COPY)
        for (; height > 0; height--, row += stride)
            copy_run(row, row + lcd_backdrop_offset, x, width);
    else if (vp->drawmode == DRMODE_COMPLEMENT)
        for (; height > 0; height--, row += stride)
            flip_run(row, x, width);
}

void lcd_fillrect(int x, int y, int width, int height)
{
    struct viewport *vp = lcd_current_viewport;
    if (clip_viewport_rect(vp, &x, &y, &width, &height, NULL, NULL))
        fill_clipped(vp, x, y, width, height);
}

void lcd_hline(int x1, int x2, int y)
{
    struct viewport *vp = lcd_current_viewport;
    if (clip_viewport_hline(vp, &x1, &x2, &y))
        fill_clipped(vp, x1, y, x2 - x1 + 1, 1);
}

void lcd_vline(int x, int y1, int y2)
{
    struct viewport *vp = lcd_current_viewport;
    if (clip_viewport_vline(vp, &x, &y1, &y2))
        fill_clipped(vp, x, y1, 1, y2 - y1 + 1);
}

/* lcd_drawpixel()'s and lcd_drawline()'s, in screen coordinates */
static void plot_pixel(int x, int y)
{
    fill_clipped(lcd_current_viewport, x, y, 1, 1);
}

void lcd_clear_viewport(void)
{
    struct viewport *vp = lcd_current_viewport;
    const int oldmode = vp->drawmode;

    vp->drawmode = (oldmode ^ DRMODE_INVERSEVID) | DRMODE_SOLID;
    if (vp->width > 0 && vp->height > 0)
        fill_clipped(vp, vp->x, vp->y, vp->width, vp->height);
    vp->drawmode = oldmode;

    if (vp == &default_vp)
        lcd_scroll_stop();
    else
        lcd_scroll_stop_viewport(vp);

    vp->flags &= ~(VP_FLAG_VP_SET_CLEAN);
}

/* Draw a partial monochrome bitmap: a bit a pixel, eight rows to a row of
 * bytes, the top one lowest */
void ICODE_ATTR lcd_mono_bitmap_part(const unsigned char *src, int src_x,
                                     int src_y, int stride, int x, int y,
                                     int width, int height)
{
    struct viewport *vp = lcd_current_viewport;
    if (!clip_viewport_rect(vp, &x, &y, &width, &height, &src_x, &src_y))
        return;

    const int mode = vp->drawmode & DRMODE_SOLID;
    const unsigned flip = vp->drawmode & DRMODE_INVERSEVID ? 0xff : 0;
    const bool backdrop = (mode & DRMODE_BG) && lcd_backdrop;
    const unsigned fg = index_of(vp->fg_pattern);
    const unsigned bg = index_of(vp->bg_pattern);
    unsigned char *row = row_address(vp, y);

    for (; height > 0; height--, src_y++, row += vp->buffer->stride)
    {
        const unsigned char *bits = src + stride * (src_y >> 3) + src_x;
        for (int i = 0; i < width; i++)
        {
            const bool set = ((bits[i] ^ flip) >> (src_y & 7)) & 1;
            if (mode == DRMODE_COMPLEMENT)
            {
                if (set)
                    put_index(row, x + i, get_index(row, x + i) ^ INDEX_MASK);
            }
            else if (set)
            {
                if (mode & DRMODE_FG)
                    put_index(row, x + i, fg);
            }
            else if (mode & DRMODE_BG)
                put_index(row, x + i, backdrop ?
                          get_index(row + lcd_backdrop_offset, x + i) : bg);
        }
    }
}

void lcd_mono_bitmap(const unsigned char *src, int x, int y, int width, int height)
{
    lcd_mono_bitmap_part(src, 0, 0, width, x, y, width, height);
}

/* A 4-bit alpha mask (0 opaque, two pixels a byte, the lower half first,
 * rows not padded), in the foreground colour or in IMAGE's */
static void ICODE_ATTR lcd_alpha_bitmap_part_mix(
    const fb_data *image, const unsigned char *alpha, int src_x, int src_y,
    int x, int y, int width, int height, int stride_image, int stride_alpha)
{
    struct viewport *vp = lcd_current_viewport;
    if (!clip_viewport_rect(vp, &x, &y, &width, &height, &src_x, &src_y))
        return;

    const int mode = vp->drawmode & DRMODE_SOLID;
    const unsigned flip = vp->drawmode & DRMODE_INVERSEVID ? 15 : 0;
    const bool backdrop = (mode & DRMODE_BG) && lcd_backdrop;
    const unsigned fg = vp->fg_pattern, bg = vp->bg_pattern;
    unsigned char *row = row_address(vp, y);

    /* plain text: the 16 steps between the two colours, kept from one
     * character to the next */
    static unsigned char steps[16];
    static unsigned steps_fg, steps_bg;
    const bool plain = mode == DRMODE_SOLID && !backdrop && !image;
    if (plain && (!steps_valid || steps_fg != fg || steps_bg != bg))
    {
        for (int i = 0; i < 16; i++)
            steps[i] = blended_index(bg, fg, i);
        steps_fg = fg;
        steps_bg = bg;
        steps_valid = true;
    }

    for (; height > 0; height--, src_y++, row += vp->buffer->stride)
    {
        unsigned a = src_y * stride_alpha + src_x;
        for (int i = x; i < x + width; i++, a++)
        {
            const unsigned level = ((alpha[a / 2] >> (a % 2 * 4)) & 15) ^ flip;
            if (plain)
            {
                put_index(row, i, steps[level]);
                continue;
            }
            if (mode == DRMODE_COMPLEMENT)
            {
                if (level < 8)
                    put_index(row, i, get_index(row, i) ^ INDEX_MASK);
                continue;
            }
            if (mode == DRMODE_FG && level == 15)
                continue;
            const unsigned under = !(mode & DRMODE_BG) ?
                    palette[get_index(row, i)] : backdrop ?
                    palette[get_index(row + lcd_backdrop_offset, i)] : bg;
            const unsigned over = !(mode & DRMODE_FG) ?
                    palette[get_index(row, i)] : image ?
                    image[src_y * stride_image + src_x + i - x] : fg;
            put_index(row, i, blended_index(under, over, level));
        }
    }
}

/* A row of pixels as the nearest colours, whole bytes at a time where it can.
 * Drawn pictures have runs of a colour, which are looked up once. */
static void ICODE_ATTR put_row(unsigned char *row, int x, const fb_data *src,
                               int width)
{
    const struct run r = split_run(x, width);
    unsigned color = *src, index = index_of(color);

#define NEXT_INDEX() \
    ({ if (*src != color) { color = *src; index = index_of(color); } \
       src++; index; })

    for (x = r.first; x < r.head_end; x++)
        put_index(row, x, NEXT_INDEX());
    for (unsigned char *p = row + x * BPP / 8; x < r.tail; x += 8, p += BPP)
    {
        uint32_t low = 0, high = 0;     /* four pixels each */
        for (int shift = 0; shift < 4 * BPP; shift += BPP)
            low |= NEXT_INDEX() << shift;
        for (int shift = 0; shift < 4 * BPP; shift += BPP)
            high |= NEXT_INDEX() << shift;
        uint64_t bits = low | (uint64_t)high << (4 * BPP);
        for (int i = 0; i < BPP; i++, bits >>= 8)
            p[i] = bits;
    }
    for (; x < r.last; x++)
        put_index(row, x, NEXT_INDEX());
#undef NEXT_INDEX
}

void ICODE_ATTR lcd_bitmap_part(const fb_data *src, int src_x, int src_y,
                                int stride, int x, int y, int width,
                                int height)
{
    struct viewport *vp = lcd_current_viewport;
    if (!clip_viewport_rect(vp, &x, &y, &width, &height, &src_x, &src_y))
        return;

    unsigned char *row = row_address(vp, y);
    src += stride * src_y + src_x;
    for (; height > 0; height--, y++, src += stride, row += vp->buffer->stride)
        if (dither)
            for (int i = 0; i < width; i++)
                put_index(row, x + i,
                          dithered_index(src[i], dither_offset(x + i, y)));
        else
            put_row(row, x, src, width);
}

/* Draw a partial native bitmap with transparency and foreground colors */
void ICODE_ATTR lcd_bitmap_transparent_part(const fb_data *src, int src_x,
                                            int src_y, int stride, int x,
                                            int y, int width, int height)
{
    struct viewport *vp = lcd_current_viewport;
    if (!clip_viewport_rect(vp, &x, &y, &width, &height, &src_x, &src_y))
        return;

    unsigned char *row = row_address(vp, y);
    const unsigned fg = index_of(vp->fg_pattern);
    src += stride * src_y + src_x;
    for (; height > 0; height--, src += stride, row += vp->buffer->stride)
        for (int i = 0; i < width; i++)
        {
            const unsigned color = src[i];
            if (color != TRANSPARENT_COLOR)
                put_index(row, x + i, color == REPLACEWITHFG_COLOR ? fg :
                                      index_of(color));
        }
}
