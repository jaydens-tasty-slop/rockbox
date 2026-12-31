/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player pictures: decoding into the frame buffer, turned so that
 * landscape pictures fill the screen.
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
#ifndef VIDEO_H
#define VIDEO_H

#include "demux.h"

enum rotation {
    ROTATE_CW = 0,  /* landscape: the picture's top at the screen's right */
    ROTATE_CCW,     /* landscape: the picture's top at the screen's left */
    ROTATE_NEVER,
};

#if LCD_WIDTH >= 240
/* A panel with room for it: small pictures drawn larger, each pixel as a
 * square of whole pixels */
#define VIDEO_ZOOM
#endif

/* Where a picture goes: scaled by 1 / 2^shift, cropped to disp_w x disp_h
 * at (crop_x, crop_y). Its top left pixel goes to row0, the next one along
 * x to row0 + dx, along y to row0 + dy, each by put_pixel(). */
struct video_target {
    fb_data *row0;
    int dx, dy;
    int pair;       /* zoomed, each pixel 2x2: from its first two pixels in
                       memory to the other two; else 0 */
    int shift;
    int crop_x, crop_y;
    int disp_w, disp_h;
};

#ifdef HAVE_LCD_PALETTE
/* The frame buffer is packed: every row is drawn into one line (dy is 0),
 * then n pixels of it from x on go to the screen as row y's */
void video_put_row(int x, int y, int n);
#else
static inline void video_put_row(int x, int y, int n)
{
    (void)x; (void)y; (void)n;
}
#endif

#if defined(HAVE_TOUCHSCREEN) && defined(VIDEO_ZOOM) && !defined(HAVE_LCD_PALETTE)
/* Large bars over the picture: drawn with every other one (osd_keep_bars(),
 * video_redraw_between()) */
#define VIDEO_KEEP_BARS
#endif

/* The pixel v at p; pair is the target's */
static inline void put_pixel(fb_data *p, fb_data v, int pair)
{
#ifdef VIDEO_ZOOM
    if (pair)
    {
        const uint32_t two = v * 0x10001u;
        __builtin_memcpy(p, &two, sizeof(two));     /* one store each */
        __builtin_memcpy(p + pair, &two, sizeof(two));
        return;
    }
#else
    (void)pair;
#endif
    *p = v;
}

/* v >> shift, limited to a byte */
#if defined(CPU_ARM) && ARM_ARCH >= 7
#define CLIP8(v, shift) ({ unsigned r_; \
    if (shift)  /* (a constant; asr #0 is no instruction) */ \
        asm ("usat %0, #8, %1, asr %2" : "=r"(r_) : "r"(v), "I"(shift) : "cc"); \
    else \
        asm ("usat %0, #8, %1" : "=r"(r_) : "r"(v) : "cc"); \
    r_; })
#else
#define CLIP8(v, shift) ({ int v_ = (v) >> (shift); \
    (unsigned)(v_ < 0 ? 0 : v_ > 255 ? 255 : v_); })
#endif

/* Called with a picture's size from its header: where it goes, or NULL */
typedef const struct video_target *video_layout_fn(int width, int height);

/* The screen as the picture is held: pixel (x, y) is at
 * origin + x * dx + y * dy */
struct canvas {
#ifndef HAVE_LCD_PALETTE
    fb_data *origin;
#endif
    int dx, dy;
    int w, h;
};

#ifdef HAVE_LCD_PALETTE
/* A rectangle of video_canvas() to the screen's coordinates */
void video_to_screen(int *x, int *y, int *w, int *h);
#endif

/* Sets up the decoder, its memory from player_alloc() */
bool video_init(const struct track *t, const uint8_t *extra, int extra_len,
                enum rotation rotation);
void video_close(void);
void video_set_rotation(enum rotation rotation);
#ifdef VIDEO_ZOOM
enum picture_size {
    PICTURE_FILL = 0,   /* as large as goes, losing less than a quarter */
    PICTURE_FIT,        /* as large as goes with all of it on the screen */
    PICTURE_ORIGINAL,   /* never enlarged */
};
void video_set_picture_size(enum picture_size size);
#endif
/* After a seek: forget the pictures held for prediction */
void video_reset(void);
/* Clear the screen and draw the next picture's borders anew */
void video_clear(void);

/* Whole-packet codecs (MJPEG, raw): decode one into the frame buffer.
 * Returns false on bad data. */
bool video_decode(const uint8_t *data, uint32_t size);
/* Codecs with prediction (MPEG): video_feed() a packet's data (in pieces
 * if need be, the first with its time, the others NO_TIME), which must
 * stay in place until video_next() returns false; each true return has
 * put a picture in the frame buffer (unless !show), its time in *ms.
 * video_feed(NULL, 0, 0) at the end gives the last picture. */
#define NO_TIME UINT32_MAX
bool video_streamed(void);
void video_feed(const uint8_t *data, uint32_t size, uint32_t ms);
bool video_next(bool show, uint32_t *ms);

/* The current picture again (to draw something else over it anew) */
bool video_redraw(void);
#ifdef VIDEO_KEEP_BARS
/* The same without the canvas's first `top` and last `bottom` rows, which
 * keep what they show. Returns false, nothing drawn, if this picture can't
 * do that: redraw all of it. */
bool video_redraw_between(int top, int bottom);
#endif
/* Whether the picture is turned, i.e. the screen is used landscape */
bool video_turned(void);
/* (before video_init(): the screen as it stands) */
const struct canvas *video_canvas(void);
/* The picture's size and how it shows, for the file info */
void video_describe(char *buf, size_t size);

#endif /* VIDEO_H */
