/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "surface.h"
#include "lib/ui/ui_internal.h"
#include "src/puzzles.h"

#ifdef HAVE_LCD_PALETTE

/* Memory is short beside the largest games, and the puzzle, which takes the
 * longest, isn't drawn anew for each strip */
UI_STRIP_ROWS(8);

/* ---- hard edges: straight into the framebuffer ---- */

/* This draws past the strips on purpose: see above */
void surface_fill(struct rect r, ui_color color)
{
    r = rect_intersection(r, ui_clip_get());
    if (rect_is_empty(r))
        return;
    rb->lcd_set_viewport(NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_set_foreground(ui_native_color(color));
    rb->lcd_fillrect(r.x, r.y, r.w, r.h);
}

void surface_dot(int x, int y, ui_color color, int opacity)
{
    fb_data under;

    if (opacity <= 0 || !rect_contains(ui_clip_get(), x, y))
        return;
    rb->lcd_read_row(x, y, 1, &under);
    color = ui_mix(RGB_UNPACK_RED(under) << 16 | RGB_UNPACK_GREEN(under) << 8 |
                   RGB_UNPACK_BLUE(under), color, opacity * 100 / 255);
    surface_fill((struct rect){ x, y, 1, 1 }, color);
}

/* ---- soft edges: on a copy of the place, a strip at a time ---- */

#define STRIP_PIXELS (LCD_WIDTH * 4)

/* On the heap: beside the largest games little of the plugins' memory is left */
static fb_data *strip_pixels;

static struct {
    struct rect left;           /* of the box, still to be drawn */
    struct rect strip;          /* being drawn; w = 0: none yet */
    struct rect clip;           /* before */
    fb_data *pixels;            /* what the library drew on before */
    int stride;
} work;

void surface_new_heap(void)
{
    strip_pixels = snewn(STRIP_PIXELS, fb_data);
}

void surface_open(struct rect box)
{
    work.clip = ui_clip_get();
    work.left = rect_intersection(box, work.clip);
    work.strip.w = 0;
    work.pixels = ui_surface_get(&work.stride);
}

static void copy_strip(void)
{
    struct rect r = work.strip;
    ptrdiff_t first_pixel = r.y * r.w + r.x;

    surface_read(r, strip_pixels, r.w);
    ui_surface_set((fb_data *)((uintptr_t)strip_pixels -
                               first_pixel * sizeof(fb_data)), r.w);
    ui_clip_restore(r);
}

bool surface_next(void)
{
    if (work.strip.w > 0)
        surface_write(work.strip, strip_pixels, work.strip.w);
    ui_clip_restore(work.clip);
    if (rect_is_empty(work.left)) {
        ui_surface_set(work.pixels, work.stride);
        return false;
    }
    work.strip = rect_cut_top(&work.left, STRIP_PIXELS / work.left.w);
    copy_strip();
    return true;
}

/* ---- as it is ---- */

void surface_read(struct rect r, fb_data *pixels, int stride)
{
    for (int row = 0; row < r.h && r.w > 0; row++)
        rb->lcd_read_row(r.x, r.y + row, r.w, pixels + row * stride);
}

/* This draws past the strips on purpose: see above */
void surface_write(struct rect r, const fb_data *pixels, int stride)
{
    struct rect seen = rect_intersection(r, ui_clip_get());

    if (rect_is_empty(seen))
        return;
    rb->lcd_set_viewport(NULL);
    rb->lcd_bitmap_part(pixels, seen.x - r.x, seen.y - r.y, stride,
                        seen.x, seen.y, seen.w, seen.h);
}

void surface_show(struct rect r)
{
    int stride;
    fb_data *pixels = ui_surface_get(&stride);

    r = rect_intersection(r, ui_clip_get());
    if (!rect_is_empty(r))
        surface_read(r, pixels + r.y * stride + r.x, stride);
}

#else

bool surface_drawn;

void surface_read(struct rect r, fb_data *pixels, int stride)
{
    struct viewport *whole = rb->lcd_set_viewport(NULL);
    const fb_data *screen = whole->buffer->fb_ptr;
    int screen_stride = whole->buffer->stride;

    for (int row = 0; row < r.h && r.w > 0; row++)
        memcpy(pixels + row * stride,
               screen + (r.y + row) * screen_stride + r.x,
               r.w * sizeof(fb_data));
}

#endif
