/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Filled shapes and rings. Each works out how far a pixel's centre is from
 * the shape's edge, in 1/16 px, and covers the pixels on the edge in part. */
#include "ui_internal.h"
#include "fixedpoint.h"

/* What is drawn on: the framebuffer, or a strip in RAM (ui_bands.c) */
static struct {
    fb_data *pixels;
    int stride;
} surface;

static struct rect clip = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

#ifdef HAVE_LCD_PALETTE
void ui_surface_set(fb_data *pixels, int stride)
{
    surface.pixels = pixels;
    surface.stride = stride;
}

fb_data *ui_surface_get(int *stride)
{
    *stride = surface.stride;
    return surface.pixels;
}

void ui_text_picture(fb_data *pixels, int width, int rows, const char *text,
                     int top)
{
    typeof(surface) screen = surface;
    struct rect previous = clip;

    memset(pixels, 0, width * rows * sizeof(fb_data));
    ui_surface_set(pixels, width);
    clip = (struct rect){ 0, 0, width, rows };
    ui_text_line(0, -top, text, 0xFFFFFF);
    clip = previous;
    surface = screen;
}
#endif

void ui_surface_init(void)
{
#ifndef HAVE_LCD_PALETTE
    struct viewport *vp = rb->lcd_set_viewport(NULL);

    surface.pixels = vp->buffer->fb_ptr;
    surface.stride = vp->buffer->stride;
#endif
    clip = (struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT };
}

void ui_draw_once(struct rect r, void (*draw)(struct rect part))
{
    ui_look_load();
    ui_surface_init();
#ifdef HAVE_LCD_PALETTE
    ui_compose(r, draw);
#else
    struct rect previous = ui_clip(r);

    draw(r);
    ui_clip_restore(previous);
#endif
}

/* ---- the clip ---- */

struct rect ui_clip(struct rect r)
{
    struct rect previous = clip;

    clip = rect_intersection(clip, r);
    if (rect_is_empty(clip))
        clip.w = clip.h = 0;
    return previous;
}

void ui_clip_restore(struct rect previous)
{
    clip = previous;
}

struct rect ui_clip_get(void)
{
    return clip;
}

bool ui_visible(struct rect r)
{
    ui_list_note_drawing(r);
    if (UI_SPEECH && ui_speech_reads())
        return rect_overlaps(ui_speech_area(), r);
    return rect_overlaps(clip, r);
}

/* ---- pixels ---- */

unsigned ui_native_color(ui_color color)
{
    return LCD_RGBPACK(color >> 16, (color >> 8) & 0xff, color & 0xff);
}

static inline int blend_channel(int under, int over, int opacity)
{
    return under + ((over - under) * opacity + 127) / 255;
}

static fb_data blend(unsigned under, ui_color color, int opacity)
{
    int red   = blend_channel(RGB_UNPACK_RED(under), color >> 16, opacity);
    int green = blend_channel(RGB_UNPACK_GREEN(under), (color >> 8) & 0xff,
                              opacity);
    int blue  = blend_channel(RGB_UNPACK_BLUE(under), color & 0xff, opacity);

    return LCD_RGBPACK(red, green, blue);
}

void ui_blend_pixel(int x, int y, ui_color color, int opacity)
{
    if (opacity <= 0 || !rect_contains(clip, x, y))
        return;

    ui_note_color(color);
    fb_data *pixel = surface.pixels + y * surface.stride + x;

    *pixel = opacity < 255 ? blend(*pixel, color, opacity)
                           : ui_native_color(color);
}

void ui_cover_row(int x, int y, const unsigned char *covered, int count,
                  ui_color color)
{
    int first = MAX(clip.x - x, 0), end = MIN(rect_right(clip) - x, count);

    if (y < clip.y || y >= rect_bottom(clip) || first >= end)
        return;
    ui_note_color(color);

    fb_data *row = surface.pixels + y * surface.stride + x;
    fb_data native = ui_native_color(color);

    for (int i = first; i < end; i++)
        if (covered[i] == 255)
            row[i] = native;
        else if (covered[i])
            row[i] = blend(row[i], color, covered[i]);
}

#ifndef HAVE_LCD_PALETTE
void ui_move_pixels(struct rect r, int dx, int dy)
{
    int rows = r.h - abs(dy), length = r.w - abs(dx);
    int step = dy > 0 ? -1 : 1;     /* not over rows still to be read */
    int y = dy > 0 ? rect_bottom(r) - 1 : r.y;

    for (; rows > 0; rows--, y += step) {
        fb_data *row = surface.pixels + y * surface.stride + r.x;
        memmove(row + MAX(dx, 0),
                row - dy * surface.stride + MAX(-dx, 0),
                length * sizeof(fb_data));
    }
}
#endif

/* ---- rectangles ---- */

/* Two pixels at a time */
static void fill_pixels(fb_data *pixel, int count, fb_data native)
{
    typedef uint32_t __attribute__((may_alias)) two_pixels;
    fb_data *end = pixel + count;

    if (((uintptr_t)pixel & 2) && pixel < end)
        *pixel++ = native;
    for (; end - pixel >= 2; pixel += 2)
        *(two_pixels *)pixel = native * 0x10001u;
    if (pixel < end)
        *pixel = native;
}

void ui_fill(struct rect r, ui_color color)
{
    fb_data native = ui_native_color(color);

    ui_list_note_drawing(r);
    r = rect_intersection(r, clip);
    if (rect_is_empty(r))
        return;
    ui_note_color(color);
    ui_fit_covered(r);

    int stride = surface.stride;
    fb_data *row = surface.pixels + r.y * stride + r.x;

    for (int rows = r.h; rows > 0; rows--, row += stride)
        fill_pixels(row, r.w, native);
}

void ui_fill_alpha(struct rect r, ui_color color, int opacity)
{
    if (r.w == 1 && r.h == 1) {
        ui_blend_pixel(r.x, r.y, color, opacity);
        return;
    }
    if (opacity >= 255) {
        ui_fill(r, color);
        return;
    }
    ui_list_note_drawing(r);
    r = rect_intersection(r, clip);
    if (opacity <= 0 || rect_is_empty(r))
        return;
    ui_note_color(color);

    /* what is under it is mostly one colour */
    fb_data under = surface.pixels[r.y * surface.stride + r.x];
    fb_data blended = blend(under, color, opacity);

    for (int y = r.y; y < rect_bottom(r); y++) {
        fb_data *pixel = surface.pixels + y * surface.stride + r.x;
        for (fb_data *end = pixel + r.w; pixel < end; pixel++) {
            if (*pixel != under) {
                under = *pixel;
                blended = blend(under, color, opacity);
            }
            *pixel = blended;
        }
    }
}

/* How far the pixel is outside the edge of a rounded rectangle (negative:
 * inside). Only the corners are round, so a pixel's place is first taken
 * relative to the nearest corner circle's centre. */
static int round_rect_distance(struct rect r, int radius, int x, int y)
{
    int half_w = UI_SUBPIXELS(r.w) / 2, half_h = UI_SUBPIXELS(r.h) / 2;
    int from_mid_x = abs(PIXEL_CENTER(x) - (UI_SUBPIXELS(r.x) + half_w));
    int from_mid_y = abs(PIXEL_CENTER(y) - (UI_SUBPIXELS(r.y) + half_h));
    int corner_x = from_mid_x - (half_w - UI_SUBPIXELS(radius));
    int corner_y = from_mid_y - (half_h - UI_SUBPIXELS(radius));

    if (corner_x > 0 && corner_y > 0)
        return ui_square_root(corner_x * corner_x + corner_y * corner_y) -
               UI_SUBPIXELS(radius);
    return MAX(corner_x, corner_y) - UI_SUBPIXELS(radius);
}

void ui_fill_round(struct rect r, int radius, ui_color color)
{
    if (ui_not_in_strip(r))
        return;
    radius = MIN(radius, MIN(r.w, r.h) / 2);

    /* all but the corners is plain */
    ui_fill(rect_inset(r, 0, radius), color);
    ui_fill((struct rect){ r.x + radius, r.y, r.w - 2 * radius, radius },
            color);
    ui_fill((struct rect){ r.x + radius, rect_bottom(r) - radius,
                           r.w - 2 * radius, radius }, color);

    int right = rect_right(r) - 1, bottom = rect_bottom(r) - 1;
    for (int dy = 0; dy < radius; dy++) {
        if (ui_row_not_in_strip(r.y + dy) && ui_row_not_in_strip(bottom - dy))
            continue;
        for (int dx = 0; dx < radius; dx++) {
            int distance = round_rect_distance(r, radius, r.x + dx, r.y + dy);
            ui_cover_pixel(r.x + dx, r.y + dy, distance, color, 255);
            ui_cover_pixel(right - dx, r.y + dy, distance, color, 255);
            ui_cover_pixel(r.x + dx, bottom - dy, distance, color, 255);
            ui_cover_pixel(right - dx, bottom - dy, distance, color, 255);
        }
    }
}

void ui_outline_round(struct rect r, int radius, int thickness, ui_color color)
{
    radius = MIN(radius, MIN(r.w, r.h) / 2);

    int band = MAX(radius, thickness);
    int half = UI_SUBPIXELS(thickness) / 2;
    ui_list_note_drawing(r);
    struct rect inside = rect_inset(r, band, band);
    struct rect seen = rect_intersection(r, clip);

    for (int y = seen.y; y < rect_bottom(seen); y++)
        for (int x = seen.x; x < rect_right(seen); x++) {
            if (rect_contains(inside, x, y)) {
                x = rect_right(inside) - 1;     /* nothing in the middle */
                continue;
            }
            int from_line = round_rect_distance(r, radius, x, y) + half;
            ui_cover_pixel(x, y, abs(from_line) - half, color, 255);
        }
}

/* ---- circles and rings ---- */

/* The pixels a circle can touch, within the clip; 1/16 px in, pixels out */
static struct rect circle_bounds(int center_x, int center_y, int radius)
{
    int left = (center_x - radius) / 16 - 1, top = (center_y - radius) / 16 - 1;
    int size = 2 * radius / 16 + 4;

    ui_list_note_drawing((struct rect){ left + 1, top + 1, size - 4, size - 4 });
    return rect_intersection((struct rect){ left, top, size, size }, clip);
}

/* The last pixel of a row that is within a distance across of a centre, given
 * as its square */
static int last_within(int center_x, int squared)
{
    return (center_x + ui_square_root(squared) - 8) / 16;
}

void ui_circle_sub(int center_x, int center_y, int radius, ui_color color,
                   int opacity)
{
    struct rect seen = circle_bounds(center_x, center_y, radius);
    int inside = MAX(radius - 8, 0), outside = radius + 8;

    for (int y = seen.y; y < rect_bottom(seen); y++)
        for (int x = seen.x; x < rect_right(seen); x++) {
            int dx = PIXEL_CENTER(x) - center_x;
            int dy = PIXEL_CENTER(y) - center_y;
            int squared = dx * dx + dy * dy;

            if (squared <= inside * inside) {
                int last = last_within(center_x, inside * inside - dy * dy);
                ui_fill_alpha((struct rect){ x, y, last - x + 1, 1 }, color,
                              opacity);
                x = last;
            } else if (squared < outside * outside)
                /* the square root only on the edge */
                ui_cover_pixel(x, y, ui_square_root(squared) - radius, color,
                               opacity);
            else if (dx > 0)
                break;
        }
}

void ui_circle_alpha(int center_x, int center_y, int radius, ui_color color,
                     int opacity)
{
    ui_circle_sub(UI_SUBPIXELS(center_x), UI_SUBPIXELS(center_y),
                  UI_SUBPIXELS(radius), color, opacity);
}

void ui_circle(int center_x, int center_y, int radius, ui_color color)
{
    ui_circle_alpha(center_x, center_y, radius, color, 255);
}

/* Is the direction (dx, dy) within the sweep from one direction clockwise to
 * another? On the screen y grows downwards, so a positive cross product is
 * clockwise. */
struct sweep { int start_x, start_y, end_x, end_y; bool over_half; };

static bool in_sweep(const struct sweep *sweep, int dx, int dy)
{
    bool after_start = sweep->start_x * dy - sweep->start_y * dx >= 0;
    bool before_end = dx * sweep->end_y - dy * sweep->end_x >= 0;

    return sweep->over_half ? after_start || before_end
                            : after_start && before_end;
}

/* `sweep` NULL: all the way round */
static void draw_ring(int center_x, int center_y, int radius, int thickness,
                      const struct sweep *sweep, ui_color color)
{
    int cx = UI_SUBPIXELS(center_x), cy = UI_SUBPIXELS(center_y);
    int half = UI_SUBPIXELS(thickness) / 2;
    int middle = UI_SUBPIXELS(radius) - half;
    int nearest = MAX(middle - half - 8, 0), farthest = middle + half + 8;
    struct rect seen = circle_bounds(cx, cy, farthest);

    for (int y = seen.y; y < rect_bottom(seen); y++)
        for (int x = seen.x; x < rect_right(seen); x++) {
            int dx = PIXEL_CENTER(x) - cx, dy = PIXEL_CENTER(y) - cy;
            int squared = dx * dx + dy * dy;

            if (squared < nearest * nearest) {
                x = last_within(cx, nearest * nearest - dy * dy);
                continue;
            }
            if (squared > farthest * farthest) {
                if (dx > 0)
                    break;
                continue;
            }
            if (sweep && !in_sweep(sweep, dx, dy))
                continue;
            int from_middle = abs(ui_square_root(squared) - middle);
            ui_cover_pixel(x, y, from_middle - half, color, 255);
        }
}

void ui_ring(int center_x, int center_y, int radius, int thickness,
             ui_color color)
{
    draw_ring(center_x, center_y, radius, thickness, NULL, color);
}

void ui_arc(int center_x, int center_y, int radius, int thickness,
            int start_degrees, int end_degrees, ui_color color)
{
    int degrees = end_degrees - start_degrees;

    if (degrees <= 0)
        return;
    if (degrees >= 360) {
        ui_ring(center_x, center_y, radius, thickness, color);
        return;
    }

    /* 64 is long enough for a direction and keeps the products small */
    struct sweep sweep = {
        .start_x = fp14_sin(start_degrees) / 64,
        .start_y = -fp14_cos(start_degrees) / 64,
        .end_x = fp14_sin(end_degrees) / 64,
        .end_y = -fp14_cos(end_degrees) / 64,
        .over_half = degrees > 180,
    };
    draw_ring(center_x, center_y, radius, thickness, &sweep, color);

    /* round ends */
    int middle = UI_SUBPIXELS(radius) - UI_SUBPIXELS(thickness) / 2;
    ui_circle_sub(UI_SUBPIXELS(center_x) + sweep.start_x * middle / 256,
                  UI_SUBPIXELS(center_y) + sweep.start_y * middle / 256,
                  UI_SUBPIXELS(thickness) / 2, color, 255);
    ui_circle_sub(UI_SUBPIXELS(center_x) + sweep.end_x * middle / 256,
                  UI_SUBPIXELS(center_y) + sweep.end_y * middle / 256,
                  UI_SUBPIXELS(thickness) / 2, color, 255);
}

/* ---- images ---- */

fb_data *ui_image_pixels(struct rect r, int *stride)
{
    ui_list_note_drawing(r);
#ifdef HAVE_LCD_PALETTE
    ui_band_has_picture(rect_intersection(r, clip));
#else
    (void)r;
#endif
    *stride = surface.stride;
    return surface.pixels;
}

void ui_image(struct rect r, const fb_data *pixels, int stride)
{
    struct rect seen = rect_intersection(r, clip);

    ui_list_note_drawing(r);
#ifdef HAVE_LCD_PALETTE
    ui_band_has_picture(seen);
#endif
    for (int y = seen.y; y < rect_bottom(seen); y++)
        memcpy(surface.pixels + y * surface.stride + seen.x,
               pixels + (y - r.y) * stride + (seen.x - r.x),
               MAX(seen.w, 0) * sizeof(fb_data));
}
