/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "canvas.h"
#include "few_colors.h"
#include "motion.h"

union canvas canvas;

/* ---- painting ---- */

void canvas_gradient(int top, int bottom, const ui_color *colors, int count)
{
    int rows = MAX((bottom - top) / CANVAS_SCALE, 1);

    top /= CANVAS_SCALE;
    for (int row = 0; row < rows && top + row < CANVAS_H; row++) {
        int place = row * (count - 1) * 100 / rows;
        int stop = place / 100;
        struct paint color = paint_of(ui_mix(colors[stop], colors[stop + 1],
                                             place % 100));
        for (int x = 0; x < CANVAS_W; x++)
            canvas.paint[top + row][x] = color;
    }
}

/* Add `color` to the dots within `radius`; how much depends on the distance,
 * in 1/256 of the radius */
static void add_round(int x, int y, int radius, ui_color color, int strength,
                      int (*strength_at)(int distance_squared))
{
    struct paint light = paint_of(color);
    int reach = MAX(radius * 256 / CANVAS_SCALE, 1);
    int to_radius = 65536 / reach;
    int column = x / CANVAS_SCALE, row = y / CANVAS_SCALE;
    int dots = reach / 256 + 1;

    for (int j = MAX(row - dots, 0); j <= MIN(row + dots, CANVAS_H - 1); j++)
        for (int i = MAX(column - dots, 0);
             i <= MIN(column + dots, CANVAS_W - 1); i++) {
            int dx = (i - column) * to_radius, dy = (j - row) * to_radius;
            int squared = (dx * dx + dy * dy) >> 8;
            if (squared < 256)
                paint_add(&canvas.paint[j][i], light,
                          strength * strength_at(squared) >> 8);
        }
}

static int fading(int squared)
{
    return (256 - squared) * (256 - squared) >> 8;
}

static int flat(int squared)
{
    return MIN((256 - squared) * 2, 256);
}

void canvas_glow(int x, int y, int radius, ui_color color, int strength)
{
    add_round(x, y, radius, color, strength, fading);
}

void canvas_disc(int x, int y, int radius, ui_color color, int strength)
{
    add_round(x, y, radius, color, strength, flat);
}

/* ---- the palette ---- */

/* Each entry holds the three colours with 4 bits more than the panel takes,
 * placed so that one addition dithers all three */
#define RED_AT   21
#define GREEN_AT 10
#define DITHER_ALL (1 | 1 << GREEN_AT | 1 << RED_AT)

static fb_data entry_color(uint32_t entry)
{
    return LCD_RGBPACK_LCD(entry >> (RED_AT + 4),
                           (entry >> (GREEN_AT + 4)) & 0x3f,
                           (entry >> 4) & 0x1f);
}

/* The pattern of the few colours tells only 4 bits of a colour apart: twice
 * as much here, so that the steps between those don't show either */
static int dither_by(void)
{
    return has_few_colors() ? 2 : 1;
}

/* 0..15 in every 4 x 4 pixels, spread evenly */
static const uint8_t dither[4][4] = {
    { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 },
};

/* A palette's levels are close enough for the few colours as they are */
#ifdef HAVE_LCD_PALETTE
static fb_data palette[256];

static void set_palette_entry(int level, uint32_t entry)
{
    palette[level] = entry_color(entry + 8 * DITHER_ALL);
}

static inline fb_data level_color(int level, int threshold)
{
    (void)threshold;
    return palette[level];
}

static inline const uint8_t *level_thresholds(int y)
{
    return dither[y & 3];
}
#else
static uint32_t palette[256];

static void set_palette_entry(int level, uint32_t entry)
{
    palette[level] = entry;
}

static inline fb_data level_color(int level, int threshold)
{
    return entry_color(palette[level] + threshold * DITHER_ALL);
}

static const uint8_t *level_thresholds(int y)
{
    static const uint8_t all_the_same[4] = { 8, 8, 8, 8 };

    return has_few_colors() ? all_the_same : dither[y & 3];
}
#endif

static uint32_t palette_entry(const struct palette_stop *from,
                              const struct palette_stop *to, int level)
{
    int part = level - from->level, all = to->level - from->level;
    uint32_t entry = 0;
    static const uint8_t places[3] = { 0, GREEN_AT, RED_AT };
    static const int16_t largest[3] = { 31 * 16, 63 * 16, 31 * 16 };

    for (int i = 0; i < 3; i++) {
        int start = (from->color >> (8 * i)) & 0xff;
        int end = (to->color >> (8 * i)) & 0xff;
        int value = start * all + (end - start) * part;
        entry |= (uint32_t)(value * largest[i] / (255 * all)) << places[i];
    }
    return entry;
}

/* For the players that show few colours at a time */
static void tell_colors(const struct palette_stop *stops)
{
    ui_color colors[8];
    int count = 0;

    do
        colors[count] = stops[count].color;
    while (stops[count++].level < 255 && count < (int)ARRAYLEN(colors));
    few_colors_choose(colors, count);
}

void canvas_set_palette(const struct palette_stop *stops)
{
    tell_colors(stops);
    for (int level = 0; level < 256; level++) {
        if (level > stops[1].level)
            stops++;
        set_palette_entry(level, palette_entry(&stops[0], &stops[1], level));
    }
}

/* ---- to the screen, a row of pixels at a time ---- */

/* The pixels between the middles of two dots are made at once, so a row
 * starts and ends half a dot outside the screen */
#define SPAN  CANVAS_SCALE
#define SPANS (CANVAS_W + 1)

static fb_data pixels[SPANS * SPAN];

/* The two rows of dots a row of pixels is between; `part` of 256 is the
 * lower one's */
struct row_mix { int upper, lower, part; };

static struct row_mix row_mix(int y)
{
    int place = ((2 * y + 1) * 256 / CANVAS_SCALE - 256) / 2;

    if (place < 0)
        return (struct row_mix){ 0, 0, 0 };
    return (struct row_mix){ place >> 8,
                             MIN((place >> 8) + 1, CANVAS_H - 1),
                             place & 0xff };
}

/* The part of the screen that is being drawn: its rows of pixels, and the
 * spans and dots they need */
struct part { int top, bottom, first_span, last_span, first_dot, last_dot; };

static struct part part_to_draw(void)
{
    struct rect clip = ui_clip((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT });
    int first = (clip.x + SPAN / 2) / SPAN;
    int last = (rect_right(clip) - 1 + SPAN / 2) / SPAN;

    ui_clip_restore(clip);
    return (struct part){ clip.y, rect_bottom(clip), first, last,
                          MAX(first - 1, 0), MIN(last, CANVAS_W - 1) };
}

static void show_pixels(int y)
{
    ui_image((struct rect){ 0, y, LCD_WIDTH, 1 }, pixels + SPAN / 2,
             LCD_WIDTH);
}

/* ---- colours ---- */

/* A row of dots, each colour from 0 to just below the panel's range times
 * 2048 (green: 1024), so that dithering doesn't overflow. Red and blue are in
 * one number, blue in the upper half: they are added up together. */
static struct { uint32_t red_blue; int green; } mixed[CANVAS_W];

static void mix_paint(struct row_mix row, const struct part *part)
{
    int below = row.part, above = 256 - below;
    int red_blue_range = 257 - 8 * dither_by();
    int green_range = 257 - 4 * dither_by();

    for (int x = part->first_dot; x <= part->last_dot; x++) {
        const struct paint *upper = &canvas.paint[row.upper][x];
        const struct paint *lower = &canvas.paint[row.lower][x];
        int red = (upper->red * above + lower->red * below) *
                  red_blue_range >> 8;
        int blue = (upper->blue * above + lower->blue * below) *
                   red_blue_range >> 8;

        mixed[x].red_blue = red | (uint32_t)blue << 16;
        mixed[x].green = (upper->green * above + lower->green * below) *
                         green_range >> 8;
    }
}

static int step_between(int from, int to)
{
    return (to - from) / SPAN;
}

static inline void paint_span(fb_data *pixel, int from_dot, int to_dot,
                              const uint8_t *threshold)
{
    uint32_t red_blue = mixed[from_dot].red_blue;
    uint32_t next = mixed[to_dot].red_blue;
    int green = mixed[from_dot].green;
    int red_step = step_between(red_blue & 0xffff, next & 0xffff);
    int blue_step = step_between(red_blue >> 16, next >> 16);
    int green_step = step_between(green, mixed[to_dot].green);
    uint32_t red_blue_step = red_step + ((uint32_t)blue_step << 16);

    red_blue += red_step / 2 + ((uint32_t)(blue_step / 2) << 16);
    green += green_step / 2;
    for (int i = 0; i < SPAN; i++) {
        int more = threshold[i];
        uint32_t dithered = red_blue + more * (128 | 128 << 16);
        int dithered_green = green + more * 64;
        pixel[i] = LCD_RGBPACK_LCD((dithered >> 11) & 0x1f,
                                   dithered_green >> 10, dithered >> 27);
        red_blue += red_blue_step;
        green += green_step;
    }
}

void canvas_draw(void)
{
    struct part part = part_to_draw();
    uint8_t thresholds[4];

    for (int y = part.top; y < part.bottom; y++) {
        for (int i = 0; i < 4; i++)
            thresholds[i] = dither[y & 3][i] * dither_by();
        mix_paint(row_mix(y), &part);
        for (int i = part.first_span; i <= part.last_span; i++)
            paint_span(pixels + i * SPAN, MAX(i - 1, 0),
                       MIN(i, CANVAS_W - 1), &thresholds[i * SPAN & 3]);
        show_pixels(y);
    }
}

/* ---- levels ---- */

static uint16_t mixed_levels[CANVAS_W];

static void mix_levels(struct row_mix row, const struct part *part)
{
    const uint8_t *upper = canvas.level[row.upper];
    const uint8_t *lower = canvas.level[row.lower];

    for (int x = part->first_dot; x <= part->last_dot; x++)
        mixed_levels[x] = upper[x] * (256 - row.part) + lower[x] * row.part;
}

static inline void level_span(fb_data *pixel, int from, int to,
                              const uint8_t *threshold)
{
    int step = (to - from) / SPAN, level = from + step / 2;

    for (int i = 0; i < SPAN; i++, level += step)
        pixel[i] = level_color(level >> 8, threshold[i]);
}

void canvas_draw_levels(void)
{
    struct part part = part_to_draw();

    for (int y = part.top; y < part.bottom; y++) {
        const uint8_t *thresholds = level_thresholds(y);

        mix_levels(row_mix(y), &part);
        for (int i = part.first_span; i <= part.last_span; i++)
            level_span(pixels + i * SPAN, mixed_levels[MAX(i - 1, 0)],
                       mixed_levels[MIN(i, CANVAS_W - 1)],
                       &thresholds[i * SPAN & 3]);
        show_pixels(y);
    }
}
