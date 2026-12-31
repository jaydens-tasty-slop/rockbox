/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "draw_cover.h"

#define WIDEST 160

static struct block_reader reader;

static fb_data native(rgb565 pixel)
{
#if LCD_DEPTH == 16 && LCD_PIXELFORMAT == RGB565
    return pixel;
#elif LCD_DEPTH == 16 && LCD_PIXELFORMAT == RGB565SWAPPED
    return swap16(pixel);
#else
    return FB_RGBPACK((pixel >> 11) << 3, (pixel >> 5 & 0x3f) << 2,
                      (pixel & 0x1f) << 3);
#endif
}

static rgb565 average(rgb565 a, rgb565 b)
{
    return (a & b) + (((a ^ b) & 0xf7de) >> 1);
}

/* ---- the picture's rows ---- */

/* The last two rows read, as a drawn row lies between two */
static rgb565 kept_rows[2][LARGE_SIDE];
static int kept_numbers[2];

static const rgb565 *picture_row(int y)
{
    int place = y & 1;

    if (kept_numbers[place] != y) {
        kept_numbers[place] = y;
        block_reader_row(&reader, y, kept_rows[place]);
    }
    return kept_rows[place];
}

/* Each pixel is the average of four places within it */
static void scale_row(fb_data *line, int width, int y)
{
    int side = reader.side, step = side * 256 / width;
    const rgb565 *upper = picture_row(y * step / 256);
    const rgb565 *lower = picture_row(MIN((y * step + step / 2) / 256,
                                          side - 1));

    for (int x = 0, place = 0; x < width; x++, place += step) {
        int left = place >> 8, right = (place + step / 2) >> 8;

        line[x] = native(average(average(upper[left], upper[right]),
                                 average(lower[left], lower[right])));
    }
}

static void copy_row(fb_data *line, int width, int y)
{
    const rgb565 *row = picture_row(y);

    for (int x = 0; x < width; x++)
        line[x] = native(row[x]);
}

/* ---- */

void draw_cover(struct rect r, const struct block *blocks, int side,
                int dimmed)
{
    static fb_data line[WIDEST];
    ui_color background = ui_colors.background;

    if (!blocks) {
        ui_fill(r, ui_mix(ui_colors.surface_high, background, dimmed));
        return;
    }
    block_reader_begin(&reader, blocks, side,
                       rgb565_pack(background >> 16, background >> 8 & 0xff,
                                   background & 0xff), dimmed * 32 / 100);
    kept_numbers[0] = kept_numbers[1] = -1;
    r.w = MIN(r.w, WIDEST);
    for (int y = 0; y < r.h; y++) {
        struct rect row = { r.x, r.y + y, r.w, 1 };

        if (!ui_visible(row))
            continue;
        if (r.w == side)
            copy_row(line, r.w, y);
        else
            scale_row(line, r.w, y);
        ui_image(row, line, r.w);
    }
}
