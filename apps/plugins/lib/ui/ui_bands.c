/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Drawing where the framebuffer holds packed palette pixels
 * (HAVE_LCD_PALETTE), which cannot be blended with or pointed at.
 *
 * The part of the screen to draw is composed in full colour in a band of
 * memory, a strip of rows at a time: the screen's draw function runs once for
 * each strip, clipped to it, and the strip then goes to the framebuffer,
 * where each pixel becomes the nearest colour of the palette. Nothing is read
 * back, so overlapping soft edges add up as they do on other players. */
#include "ui_internal.h"

/* ---- bands ---- */

static struct rect picture;             /* what of the strip is an image */
static bool last_strip;

/* Let the shapes draw on the band as if the whole screen was there */
static void draw_on_band(struct rect strip)
{
    ptrdiff_t first_pixel = strip.y * strip.w + strip.x;

    ui_surface_set((fb_data *)((uintptr_t)ui_band -
                               first_pixel * sizeof(fb_data)), strip.w);
}

static void send_band(struct rect strip)
{
    if (memcmp(&picture, &strip, sizeof(strip)) != 0)
        rb->lcd_bitmap(ui_band, strip.x, strip.y, strip.w, strip.h);
    if (rect_is_empty(picture))
        return;

    /* an image's colours are mixed from the palette's */
    rb->lcd_set_dither(true);
    rb->lcd_bitmap_part(ui_band, picture.x - strip.x, picture.y - strip.y,
                        strip.w, picture.x, picture.y, picture.w, picture.h);
    rb->lcd_set_dither(false);
}

void ui_band_has_picture(struct rect seen)
{
    if (!rect_is_empty(seen))
        picture = rect_is_empty(picture) ? seen : rect_union(picture, seen);
}

void ui_compose(struct rect part, void (*draw)(struct rect strip))
{
    rb->lcd_set_viewport(NULL);
    while (!rect_is_empty(part)) {
        struct rect strip = rect_cut_top(&part, ui_band_pixels / part.w);
        struct rect previous = ui_clip(strip);

        last_strip = rect_is_empty(part);
        picture = (struct rect){ 0, 0, 0, 0 };
        draw_on_band(strip);
        draw(strip);
        send_band(strip);
        ui_clip_restore(previous);
    }
}

bool ui_not_needed_in_strip(struct rect r)
{
    return ui_not_in_strip(r) && !last_strip;
}

/* The pixels are the palette's own colours: nothing is lost on the way */
void ui_move_pixels(struct rect r, int dx, int dy)
{
    int rows = r.h - abs(dy), length = r.w - abs(dx);
    int step = dy > 0 ? -1 : 1;     /* not over rows still to be read */
    int y = dy > 0 ? rect_bottom(r) - 1 : r.y;

    rb->lcd_set_viewport(NULL);
    for (; rows > 0; rows--, y += step) {
        rb->lcd_read_row(r.x + MAX(-dx, 0), y - dy, length, ui_band);
        rb->lcd_bitmap(ui_band, r.x + MAX(dx, 0), y, length, 1);
    }
}
