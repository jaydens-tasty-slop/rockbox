/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "text_row.h"

#define MAX_BYTES   256
#define SHADES      32                  /* from the background to the text */
#define FULL_SIZE   256

/* The picture is made in bands of a few rows, from top to bottom, so that the
 * font's height doesn't matter for the memory */
static struct {
    fb_data *pixels;                    /* the same memory, for the text */
    unsigned char *cover;               /* how much of each pixel the text
                                         * covers, 0..255 */
    const char *text;
    int top;                            /* the first row in it; or NO_BAND */
} band;
#define BAND_ROWS   4
#define NO_BAND     (-2 * BAND_ROWS)

static fb_data text_shades[SHADES], filled_shades[SHADES];

size_t text_row_memory(void)
{
    return LCD_WIDTH * BAND_ROWS * sizeof(fb_data);
}

void text_row_init(void *memory)
{
    band.pixels = memory;
    band.cover = memory;
}

/* ---- the picture ---- */

static void make_band(int top)
{
    band.top = top;
    ui_text_picture(band.pixels, LCD_WIDTH, BAND_ROWS, band.text, top);
    /* white on black: any channel is the cover. A byte is no larger than a
     * pixel, so this can be done in place. */
    for (int i = 0; i < LCD_WIDTH * BAND_ROWS; i++) {
        fb_data pixel = band.pixels[i];
        band.cover[i] = FB_UNPACK_GREEN(pixel);
    }
}

/* ---- colours ---- */

static void mix_shades(fb_data shades[SHADES], ui_color background,
                       ui_color color, int fade)
{
    for (int i = 0; i < SHADES; i++) {
        ui_color mixed = ui_mix(background, color,
                                i * fade / (SHADES - 1));
        shades[i] = FB_RGBPACK(mixed >> 16, (mixed >> 8) & 0xff,
                               mixed & 0xff);
    }
}

/* Percent of the colour that is left at this height */
static int fade_at(struct rect view, int y, const struct row_look *look)
{
    int from_top = y - view.y, from_bottom = rect_bottom(view) - 1 - y;

    if (from_top < look->fade_above)
        return from_top * 100 / look->fade_above;
    if (from_bottom < look->fade_below)
        return from_bottom * 100 / look->fade_below;
    return 100;
}

/* ---- enlarging ---- */

/* Two rows of the picture and how far between them, 0..255 */
struct source_rows { const unsigned char *upper, *lower; int part; };

/* `position`: the picture's height, in 1/256 pixels. Above
 * and below it there is no text. */
static struct source_rows rows_at(int position)
{
    int y = position >> 8;

    if (y < band.top || y + 1 >= band.top + BAND_ROWS)
        make_band(y);
    const unsigned char *row = band.cover + (y - band.top) * LCD_WIDTH;
    return (struct source_rows){ row, row + LCD_WIDTH, position & 255 };
}

/* Enlarged edges are soft: steepen them by as much */
static inline int sharpen(int cover, int scale)
{
    cover = 128 + (cover - 128) * scale / FULL_SIZE;
    return cover < 0 ? 0 : cover > 255 ? 255 : cover;
}

static inline int cover_at(const struct source_rows *rows, int position,
                           int width)
{
    int x = position >> 16, part = (position >> 8) & 255;
    int left = 0, right = 0;

    if (x >= 0)
        left = rows->upper[x] * (256 - rows->part) +
               rows->lower[x] * rows->part;
    if (x + 1 < width)
        right = rows->upper[x + 1] * (256 - rows->part) +
                rows->lower[x + 1] * rows->part;
    return (left * (256 - part) + right * part) >> 16;
}

struct span { int from, to; };          /* pixels of the row */

static struct span filled_span(const struct row_look *look, int width)
{
    int filled = MIN(look->filled_width, width);

    if (look->from_right)
        return (struct span){ width - filled, width };
    return (struct span){ 0, filled };
}

/* One line of pixels, `width` of them */
static void enlarge_line(fb_data *line, int width, int source_width,
                         const struct source_rows *rows, int scale,
                         struct span filled)
{
    int step = (256 << 16) / scale;
    int position = step / 2 - (1 << 15);        /* the pixels' centres */

    for (int x = 0; x < width; x++, position += step) {
        int cover = sharpen(cover_at(rows, position, source_width), scale);
        const fb_data *shades = x >= filled.from && x < filled.to
                                ? filled_shades : text_shades;
        line[x] = shades[cover * SHADES / 256];
    }
}

void text_row_draw(struct rect view, int x, int y, const char *text,
                   int length, int width, int scale,
                   const struct row_look *look)
{
    static fb_data line[LCD_WIDTH];
    char row_text[MAX_BYTES];
    int source_width = MIN(width, LCD_WIDTH);
    int shown_width = MIN(source_width * scale / FULL_SIZE, LCD_WIDTH - x);
    int top = y / UI_SUBPIXELS(1);
    struct rect area = { x, top, shown_width,
                         ui_metrics.text * scale / FULL_SIZE + 2 };
    struct span filled = filled_span(look, shown_width);
    int last_fade = -1;

    area = rect_intersection(area, view);
    if (rect_is_empty(area) || !ui_visible(area))
        return;
    length = MIN(length, MAX_BYTES - 1);
    memcpy(row_text, text, length);
    row_text[length] = '\0';
    band.text = row_text;
    band.top = NO_BAND;
    for (int line_y = area.y; line_y < rect_bottom(area); line_y++) {
        struct rect pixels = { x, line_y, shown_width, 1 };
        int from_top = UI_SUBPIXELS(line_y) + UI_SUBPIXELS(1) / 2 - y;
        struct source_rows rows = rows_at(from_top * (16 * FULL_SIZE) /
                                          scale - 128);
        int fade = fade_at(view, line_y, look);

        if (!ui_visible(pixels))
            continue;
        if (fade != last_fade) {
            mix_shades(text_shades, look->background, look->text, fade);
            mix_shades(filled_shades, look->background, look->filled, fade);
            last_fade = fade;
        }
        enlarge_line(line, shown_width, source_width, &rows, scale, filled);
        ui_image(pixels, line, LCD_WIDTH);
    }
    band.text = NULL;
}
