/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "lib/ui/ui.h"
#include "picture_draw.h"
#include "dithered.h"

#define WHOLE 256                       /* one pixel of the result */

/* Sums for one row of the result: each source pixel counts by how much of
 * the result's pixel it covers, so a full sum is WHOLE * WHOLE. */
struct sums { uint32_t red, green, blue; };
static struct sums row_sums[LCD_WIDTH];
static fb_data borrowed_row[LCD_WIDTH];

static fb_data *display_row(int y)
{
    struct viewport *viewport = *(rb->screens[SCREEN_MAIN]->current_viewport);
    return viewport->buffer->fb_ptr + y * LCD_WIDTH;
}

/* What is being redrawn of r. */
static struct rect visible_part(struct rect r)
{
    struct rect whole = ui_clip(r);     /* narrows the clip... */
    struct rect both = ui_clip(r);      /* ...and reads it */
    ui_clip_restore(whole);
    return both;
}

void picture_draw_plain(const struct image_decoder *decoder, struct image_info *info)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    struct rect image = rect_centered(screen, MIN(info->width, LCD_WIDTH),
                                      MIN(info->height, LCD_HEIGHT));

    ui_fill(screen, 0);
    image = visible_part(image);
    if (rect_is_empty(image))
        return;
    /* The decoders center a small picture themselves. */
    decoder->draw_image_rect(info, image.x - MAX(0, (LCD_WIDTH - info->width) / 2),
                             image.y - MAX(0, (LCD_HEIGHT - info->height) / 2),
                             image.w, image.h);
}

/* ---- Fitted ------------------------------------------------------------------- */

/* A decoder can only draw on the display. Its bottom row serves as paper:
 * part of a source row is drawn there, and read back. */
static const fb_data *read_source(const struct image_decoder *decoder,
                                  const struct image_info *info, int x, int y, int width)
{
    struct image_info piece = *info;
    int left = MAX(0, (LCD_WIDTH - info->width) / 2);
    int row = LCD_HEIGHT - 1 - MAX(0, (LCD_HEIGHT - info->height) / 2);

    piece.x = x;
    piece.y = y - row;
    decoder->draw_image_rect(&piece, 0, row, width, 1);
    return display_row(LCD_HEIGHT - 1) + left;
}

static void add_pixel(struct sums *sums, fb_data pixel, uint32_t weight)
{
    sums->red += FB_UNPACK_RED(pixel) * weight;
    sums->green += FB_UNPACK_GREEN(pixel) * weight;
    sums->blue += FB_UNPACK_BLUE(pixel) * weight;
}

/* Adds source pixels first... to the row's sums; `height` is how much of the
 * result's row they cover. */
static void add_piece(const fb_data *pixels, int first, int count, int source_width,
                      int width, int height)
{
    int start = (int64_t)first * width * WHOLE / source_width;

    for (int i = 0; i < count; i++)
    {
        int end = (int64_t)(first + i + 1) * width * WHOLE / source_width;
        int target = start / WHOLE, border = (target + 1) * WHOLE;

        if (end <= border)
            add_pixel(&row_sums[target], pixels[i], (end - start) * height);
        else
        {
            add_pixel(&row_sums[target], pixels[i], (border - start) * height);
            add_pixel(&row_sums[target + 1], pixels[i], (end - border) * height);
        }
        start = end;
    }
}

static void add_source_row(const struct image_decoder *decoder, const struct image_info *info,
                           int y, int width, int height)
{
    for (int x = 0; x < info->width; x += LCD_WIDTH)
    {
        int count = MIN(LCD_WIDTH, info->width - x);
        add_piece(read_source(decoder, info, x, y, count), x, count, info->width, width, height);
    }
}

static void build_row(const struct image_decoder *decoder, const struct image_info *info,
                      int row, int width, int height)
{
    int top = row * WHOLE, bottom = top + WHOLE;
    int y = (int64_t)top * info->height / (height * WHOLE);

    rb->memset(row_sums, 0, width * sizeof(row_sums[0]));
    for (; y < info->height; y++)
    {
        int start = (int64_t)y * height * WHOLE / info->height;
        int end = (int64_t)(y + 1) * height * WHOLE / info->height;
        if (start >= bottom)
            break;
        int covered = MIN(end, bottom) - MAX(start, top);
        if (covered > 0)
            add_source_row(decoder, info, y, width, covered);
    }
}

/* Pixels first to end - 1 of row y; row is where its pixel 0 goes. */
static void put_row(fb_data *row, int y, int first, int end)
{
    const int shift = 16;               /* WHOLE * WHOLE */

    for (int i = first; i < end; i++)
        row[i] = dithered_pixel(row_sums[i].red >> shift, row_sums[i].green >> shift,
                                row_sums[i].blue >> shift, i, y);
}

void picture_draw_fitted(const struct image_decoder *decoder, struct image_info *info,
                         int width, int height)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    struct rect image = rect_centered(screen, width, height);
    struct rect visible = visible_part(image);
    size_t row_size = LCD_WIDTH * sizeof(fb_data);
    fb_data *paper = display_row(LCD_HEIGHT - 1);

    ui_fill(screen, 0);
    /* The bottom row may show something that isn't redrawn now. */
    rb->memcpy(borrowed_row, paper, row_size);
    for (int y = visible.y; y < visible.y + visible.h; y++)
    {
        build_row(decoder, info, y - image.y, width, height);
        rb->memcpy(paper, borrowed_row, row_size);
        put_row(display_row(y) + image.x, y, visible.x - image.x,
                rect_right(visible) - image.x);
    }
}
