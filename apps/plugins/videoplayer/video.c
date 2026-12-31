/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player pictures.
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
#include "video.h"
#include "mjpeg.h"
#include "mpeg.h"

static const struct vformat *vid;
static enum rotation rot_pref;
#ifdef HAVE_LCD_PALETTE
#define LINE_LEN (LCD_WIDTH > LCD_HEIGHT ? LCD_WIDTH : LCD_HEIGHT)
static fb_data line[LINE_LEN];
static int left, top;           /* the picture's place on the canvas */
#else
static fb_data *fb;
#endif

/* Layout for pictures of src_w x src_h: the screen as the picture sees it */
static int src_w, src_h;
static bool turned;
static struct canvas canvas;
static int step;                /* uncompressed: every step-th pixel, else 1 */
static int out_w, out_h;        /* the scaled picture */
#ifdef VIDEO_ZOOM
static enum picture_size size_pref;
static int zoom = 1;            /* each pixel zoom x zoom */
#else
#define zoom 1
#endif
static bool need_clear;
static struct video_target target;
/* The last whole-packet picture, to draw again */
static const uint8_t *last_data;
static uint32_t last_size;

/* Whether enough of a picture is on the screen: "shown" of its "all" pixels.
 * Else it is drawn smaller. */
static inline bool enough_shows(int shown, int all)
{
#ifdef VIDEO_ZOOM
    if (size_pref == PICTURE_FIT)
        return shown == all;
    if (size_pref == PICTURE_FILL)  /* 176x144 at 2x loses 24% of it; */
        return shown * 4 > all * 3; /* 4:3 across a narrow screen, 25% */
#endif
    return shown * 5 >= all * 4;
}

/* The downscale for a picture: the one that fits, or one step less if
 * cropping that leaves enough of it */
static int fit_shift(int w, int h, int max_shift)
{
    int shift = 0;
    while (shift < max_shift &&
           ((w >> shift) > canvas.w || (h >> shift) > canvas.h))
        shift++;
    if (shift > 0)
    {
        const int larger_w = w >> (shift - 1), larger_h = h >> (shift - 1);
        const int shown = MIN(larger_w, canvas.w) * MIN(larger_h, canvas.h);
        if (enough_shows(shown, larger_w * larger_h))
            shift--;
    }
    return shift;
}

#ifdef VIDEO_ZOOM
/* How many pixels of a w x h picture the screen holds at this zoom */
static int pixels_shown(int w, int h, int at_zoom)
{
    return MIN(w, canvas.w / at_zoom) * MIN(h, canvas.h / at_zoom);
}

/* The largest zoom for a picture that needs no downscale. No picture pixel
 * gets larger than the screen, whatever size the file claims. */
static int best_zoom(int w, int h)
{
    int best = 1;

    if (size_pref == PICTURE_ORIGINAL)
        return 1;
    while (best < MIN(canvas.w, canvas.h) &&
           enough_shows(pixels_shown(w, h, best + 1), w * h))
        best++;
    return best;
}
#endif

/* The screen as the picture is held: turned if that suits its shape */
static struct canvas held_canvas(void)
{
#ifdef HAVE_LCD_PALETTE     /* (no origin: only which way it is turned) */
    if (!turned)
        return (struct canvas){ 1, LCD_WIDTH, LCD_WIDTH, LCD_HEIGHT };
    if (rot_pref == ROTATE_CW)
        return (struct canvas){ LCD_WIDTH, -1, LCD_HEIGHT, LCD_WIDTH };
    return (struct canvas){ -LCD_WIDTH, 1, LCD_HEIGHT, LCD_WIDTH };
#else
    if (!turned)
        return (struct canvas){ fb, 1, LCD_WIDTH, LCD_WIDTH, LCD_HEIGHT };
    if (rot_pref == ROTATE_CW)
        return (struct canvas){ fb + LCD_WIDTH - 1, LCD_WIDTH, -1,
                                LCD_HEIGHT, LCD_WIDTH };
    return (struct canvas){ fb + (LCD_HEIGHT - 1) * LCD_WIDTH, -LCD_WIDTH, 1,
                            LCD_HEIGHT, LCD_WIDTH };
#endif
}

/* How a picture too large for the screen is shrunk */
struct downscale {
    int shift;      /* by the decoder, to 1 / 2^shift */
    int step;       /* uncompressed: every step-th pixel is taken */
};

static struct downscale choose_downscale(int w, int h)
{
    switch (vid->codec)
    {
    case VC_MJPEG:
        return (struct downscale){ fit_shift(w, h, 3), 1 };
    case VC_MPEG:
        return (struct downscale){ fit_shift(w, h, 1), 1 };
    default:
        return (struct downscale){ 0, MAX((w + canvas.w - 1) / canvas.w,
                                          (h + canvas.h - 1) / canvas.h) };
    }
}

/* Where the picture's pixels go once its top left one is at (x, y) of the
 * canvas */
#ifdef HAVE_LCD_PALETTE
static void place_pixels(struct video_target *place, int x, int y)
{
    /* one row at a time, which video_put_row() zooms and puts there */
    left = x;
    top = y;
    place->row0 = line;
    place->dx = 1;
    place->dy = 0;
    place->pair = 0;
}
#else
static void place_pixels(struct video_target *place, int x, int y)
{
    place->row0 = canvas.origin + x * canvas.dx + y * canvas.dy;
    place->dx = canvas.dx;
    place->dy = canvas.dy;
    place->pair = 0;
    if (zoom == 2)  /* by put_pixel(); larger, by enlarge_picture() */
    {
        /* the canvas's axis along the framebuffer's rows, maybe backwards:
         * a pair starts at its first pixel in memory */
        const int along = turned ? canvas.dy : canvas.dx;
        place->pair = turned ? canvas.dx : canvas.dy;
        place->row0 += MIN(along, 0);
        place->dx *= 2;
        place->dy *= 2;
    }
}
#endif

/* The scaled picture in the middle of the canvas, what is too much cut off
 * evenly */
static struct video_target centred_target(int shift)
{
    const int disp_w = MIN(out_w, canvas.w / zoom);
    const int disp_h = MIN(out_h, canvas.h / zoom);
    struct video_target centred = {
        .shift = shift,
        .crop_x = (out_w - disp_w) / 2,
        .crop_y = (out_h - disp_h) / 2,
        .disp_w = disp_w,
        .disp_h = disp_h,
    };

    place_pixels(&centred, (canvas.w - disp_w * zoom) / 2,
                 (canvas.h - disp_h * zoom) / 2);
    return centred;
}

static void layout(int w, int h)
{
    src_w = w;
    src_h = h;
    turned = rot_pref != ROTATE_NEVER && w > h;
    canvas = held_canvas();

    const struct downscale down = choose_downscale(w, h);
    step = down.step;
    out_w = w / step >> down.shift;
    out_h = h / step >> down.shift;
#ifdef VIDEO_ZOOM
    zoom = out_w == w && out_h == h ? best_zoom(w, h) : 1;
#endif
    target = centred_target(down.shift);
    need_clear = true;
}

#ifdef VIDEO_ZOOM
void video_set_picture_size(enum picture_size size)
{
    size_pref = size;
    if (vid)
        layout(src_w, src_h);
}
#endif

#if defined(VIDEO_ZOOM) && !defined(HAVE_LCD_PALETTE)
/* One picture pixel as size x size screen pixels. (Unrolled: a constant
 * size leaves only the writes.) */
static inline __attribute__((always_inline))
void put_block(fb_data *corner, int dx, int dy, int size, fb_data pixel)
{
#pragma GCC unroll 4
    for (int row = 0; row < size; row++)
#pragma GCC unroll 4
        for (int column = 0; column < size; column++)
            corner[row * dy + column * dx] = pixel;
}

/* The picture enlarged where it is, from the far corner back: no pixel is
 * overwritten before it is read. Inlined, so a constant size makes a fast
 * loop. */
static inline __attribute__((always_inline)) void enlarge(int size)
{
    const struct video_target *t = &target;
    const int dx = t->dx, dy = t->dy;

    for (int y = t->disp_h - 1; y >= 0; y--)
    {
        const fb_data *from = t->row0 + y * dy + (t->disp_w - 1) * dx;
        fb_data *to = t->row0 + size * y * dy + size * (t->disp_w - 1) * dx;
        for (int x = t->disp_w; x > 0; x--, from -= dx, to -= size * dx)
            put_block(to, dx, dy, size, *from);
    }
}

static void NO_INLINE enlarge_picture(void)
{
    switch (zoom)
    {
    case 3:     enlarge(3); break;
    default:    enlarge(zoom); break;
    }
}

/* After each decode: apart from the work, so that a picture drawn at its
 * size (twice included) costs two tests */
static inline bool zoomed(bool drawn)
{
    if (drawn && zoom > 2)
        enlarge_picture();
    return drawn;
}
#else   /* no zoom, or video_put_row() enlarges each row as it draws it */
static inline bool zoomed(bool drawn)
{
    return drawn;
}
#endif

#ifdef HAVE_LCD_PALETTE
void video_to_screen(int *x, int *y, int *w, int *h)
{
    if (!vid || !turned)
        return;
    const int held_x = *x, held_y = *y, held_w = *w, held_h = *h;
    if (rot_pref == ROTATE_CW)
    {
        *x = LCD_WIDTH - held_y - held_h;
        *y = held_x;
    }
    else
    {
        *x = held_y;
        *y = LCD_HEIGHT - held_x - held_w;
    }
    *w = held_h;
    *h = held_w;
}

void video_put_row(int x, int y, int n)
{
    static fb_data enlarged[LINE_LEN];
    const bool backwards = turned && rot_pref != ROTATE_CW;
    const fb_data *pixels = line + x;
    int screen_x = left + x * zoom, screen_y = top + y * zoom;
    int width = n * zoom, height = zoom;

    video_to_screen(&screen_x, &screen_y, &width, &height);
    if (backwards || zoom > 1)
    {
        fb_data *to = backwards ? enlarged + n * zoom - 1 : enlarged;
        for (int i = 0; i < n; i++)
            for (int copy = 0; copy < zoom; copy++, to += backwards ? -1 : 1)
                *to = pixels[i];
        pixels = enlarged;
    }
    for (int copy = 0; copy < zoom; copy++)
        if (turned)
            rb->lcd_bitmap_part(pixels, 0, 0, 1, screen_x + copy, screen_y,
                                1, height);
        else
            rb->lcd_bitmap(pixels, screen_x, screen_y + copy, width, 1);
}
#endif

void video_close(void)
{
    vid = NULL;
}

bool video_init(const struct track *track, const uint8_t *extra, int extra_len,
                enum rotation rotation)
{
    struct viewport *viewport = rb->lcd_set_viewport(NULL);

    vid = &track->video;
    rot_pref = rotation;
#ifdef HAVE_LCD_PALETTE
    (void)viewport;
#else
    fb = viewport->buffer->fb_ptr;
#endif
    last_data = NULL;
    if ((vid->codec == VC_MJPEG && !mjpeg_init()) ||
        (vid->codec == VC_MPEG &&
         !mpeg_init(extra, extra_len, vid->width, vid->height)))
    {
        vid = NULL;     /* no picture: messages go on the plain screen */
        return false;
    }
    layout(vid->width, vid->height);
    return true;
}

void video_set_rotation(enum rotation rotation)
{
    rot_pref = rotation;
    layout(src_w, src_h);
}

void video_reset(void)
{
    if (vid->codec == VC_MPEG)
        mpeg_reset();
    last_data = NULL;
}

void video_clear(void)
{
    need_clear = true;
}

bool video_turned(void)
{
    return turned;
}

const struct canvas *video_canvas(void)
{
    static struct canvas screen;
    if (vid)
        return &canvas;
#ifdef HAVE_LCD_PALETTE
    screen = (struct canvas){ 1, LCD_WIDTH, LCD_WIDTH, LCD_HEIGHT };
#else
    screen = (struct canvas){ rb->lcd_set_viewport(NULL)->buffer->fb_ptr, 1,
                              LCD_WIDTH, LCD_WIDTH, LCD_HEIGHT };
#endif
    return &screen;
}

static void clear_screen(void)
{
    /* the picture covers it all: nothing of the last one stays */
    if (target.disp_w * zoom < canvas.w || target.disp_h * zoom < canvas.h)
#ifdef HAVE_LCD_PALETTE
        rb->lcd_clear_display();
#else
        rb->memset(fb, 0, LCD_WIDTH * LCD_HEIGHT * sizeof(fb_data));
#endif
    need_clear = false;
}

static const struct video_target *picture_layout(int w, int h)
{
    /* stock players never check the frame size: neither do their files */
    if (w != src_w || h != src_h)
        layout(w, h);
    if (need_clear)
        clear_screen();
    return &target;
}

static inline fb_data rgb565(unsigned value)
{
#if LCD_PIXELFORMAT == RGB565SWAPPED
    return swap16(value);
#else
    return value;
#endif
}

/* 0rrrrrgg gggbbbbb -> rrrrrggg ggxbbbbb (the top green bit copied down) */
static inline fb_data rgb555(unsigned value)
{
    return rgb565(((value & 0x7fe0) << 1) | ((value >> 4) & 0x20) |
                  (value & 0x1f));
}

static bool decode_raw(const uint8_t *data, uint32_t size)
{
    const int pixel_bytes = vid->codec == VC_BGR24 ? 3 : 2;
    const uint32_t stride = (src_w * pixel_bytes + 3) & ~3u;    /* as in DIBs */
    const struct video_target *place = picture_layout(src_w, src_h);

    if (size < stride * src_h)
        return false;
    for (int row = 0; row < place->disp_h; row++)
    {
        int src_y = (row + place->crop_y) * step;
        if (vid->bottom_up)
            src_y = src_h - 1 - src_y;
        const uint8_t *from = data + src_y * stride +
                              place->crop_x * step * pixel_bytes;
        fb_data *to = place->row0 + row * place->dy;
        int pixels = place->disp_w;
        switch (vid->codec)
        {
        case VC_RGB565:
            for (; pixels > 0; pixels--, from += step * 2, to += place->dx)
                put_pixel(to, rgb565(from[0] | (from[1] << 8)), place->pair);
            break;
        case VC_RGB555:
            for (; pixels > 0; pixels--, from += step * 2, to += place->dx)
                put_pixel(to, rgb555(from[0] | (from[1] << 8)), place->pair);
            break;
        default:
            for (; pixels > 0; pixels--, from += step * 3, to += place->dx)
                put_pixel(to, FB_RGBPACK(from[2], from[1], from[0]),
                          place->pair);
            break;
        }
        video_put_row(0, row, place->disp_w);
    }
    return true;
}

bool video_decode(const uint8_t *data, uint32_t size)
{
    last_data = data;
    last_size = size;
    if (vid->codec == VC_MJPEG)
        return zoomed(mjpeg_decode(data, size, picture_layout));
    return zoomed(decode_raw(data, size));
}

bool video_streamed(void)
{
    return vid->codec == VC_MPEG;
}

void video_feed(const uint8_t *data, uint32_t size, uint32_t ms)
{
    mpeg_feed(data, size, ms);
}

bool video_next(bool show, uint32_t *ms)
{
    bool ready = mpeg_next(picture_layout, show, ms);
    zoomed(ready && show);
    return ready;
}

bool video_redraw(void)
{
    if (vid->codec == VC_MPEG)
        return zoomed(mpeg_redraw(picture_layout));
    return last_data && video_decode(last_data, last_size);
}

#ifdef VIDEO_KEEP_BARS
static struct video_target between;

static const struct video_target *between_layout(int w, int h)
{
    return w == src_w && h == src_h ? &between : NULL;
}

bool video_redraw_between(int top, int bottom)
{
    if (vid->codec != VC_MPEG || need_clear || zoom > 2 ||
        top % zoom || bottom % zoom ||
        target.disp_w * zoom < canvas.w || target.disp_h * zoom < canvas.h)
        return false;
    between = target;
    between.row0 += top * canvas.dy;
    between.crop_y += top / zoom;
    between.disp_h -= (top + bottom) / zoom;
    return mpeg_redraw(between_layout);
}
#endif

void video_describe(char *buf, size_t size)
{
    int scale = step << target.shift;
    const char *how = target.disp_w < out_w || target.disp_h < out_h ?
                      ", cropped" : "";
    if (scale > 1)
        rb->snprintf(buf, size, "%dx%d, 1/%d%s", src_w, src_h, scale, how);
    else if (zoom > 1)
        rb->snprintf(buf, size, "%dx%d, %dx%s", src_w, src_h, zoom, how);
    else
        rb->snprintf(buf, size, "%dx%d%s", src_w, src_h, how);
}
