/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "png_rows.h"

/* Zeros before the row stand for the pixel to the left of the first one. */
#define ROW_MARGIN 8

struct pass { uint8_t x, y, x_step, y_step; };

static const struct pass whole_picture = { 0, 0, 1, 1 };
static const struct pass passes[] = {
    { 0, 0, 8, 8 }, { 4, 0, 8, 8 }, { 0, 4, 4, 8 }, { 2, 0, 4, 4 },
    { 0, 2, 2, 4 }, { 1, 0, 2, 2 }, { 0, 1, 1, 2 } };

enum { FILTER_NONE, FILTER_LEFT, FILTER_UP, FILTER_AVERAGE, FILTER_NEAREST };

/* ---- Passes ------------------------------------------------------------------------ */

static const struct pass *current_pass(const struct png_rows *rows)
{
    return rows->png->interlaced ? &passes[rows->pass] : &whole_picture;
}

static int pass_count(const struct png_file *png)
{
    return png->interlaced ? (int)ARRAYLEN(passes) : 1;
}

static int steps(int size, int start, int step)
{
    return size > start ? (size - start - 1) / step + 1 : 0;
}

static int row_pixels(const struct png_rows *rows)
{
    const struct pass *pass = current_pass(rows);
    return steps(rows->png->width, pass->x, pass->x_step);
}

static int pass_rows(const struct png_rows *rows)
{
    const struct pass *pass = current_pass(rows);
    return steps(rows->png->height, pass->y, pass->y_step);
}

static uint64_t bytes_for(const struct png_file *png, int pixels)
{
    return ((uint64_t)pixels * png->pixel_bits + 7) / 8;
}

/* Passes of a tiny picture can be empty: those have no data at all. */
static void start_pass(struct png_rows *rows)
{
    while (rows->pass < pass_count(rows->png) && (!row_pixels(rows) || !pass_rows(rows)))
        rows->pass++;
    if (rows->pass == pass_count(rows->png))
        return;
    rows->pass_row = 0;
    rows->row_size = bytes_for(rows->png, row_pixels(rows));
    rb->memset(rows->bytes, 0, rows->row_size);
}

/* ---- Rows --------------------------------------------------------------------------- */

uint64_t png_rows_memory(const struct png_file *png)
{
    return ROW_MARGIN + bytes_for(png, png->width);
}

void png_rows_start(struct png_rows *rows, const struct png_file *png, void *memory)
{
    rows->png = png;
    rows->bytes = (uint8_t *)memory + ROW_MARGIN;
    rows->pixel_size = MAX(1, png->pixel_bits / 8);
    rows->pass = rows->finished = 0;
    rows->in_row = false;
    rb->memset(memory, 0, ROW_MARGIN);
    start_pass(rows);
}

static void start_row(struct png_rows *rows, int filter)
{
    rows->filter = filter;
    rows->in_row = true;
    rows->position = 0;
    rows->corner_position = 0;
    rb->memset(rows->corner, 0, sizeof(rows->corner));
}

/* False if that was the last one, or no more are wanted. */
static bool finish_row(struct png_rows *rows)
{
    const struct pass *pass = current_pass(rows);
    const struct png_row_place place = {
        .x = pass->x, .x_step = pass->x_step, .y = pass->y + rows->pass_row * pass->y_step,
        .count = row_pixels(rows) };

    rows->in_row = false;
    rows->finished++;
    if (!rows->take_row(rows, &place))
        return false;
    if (++rows->pass_row == pass_rows(rows))
    {
        rows->pass++;
        start_pass(rows);
    }
    return rows->pass < pass_count(rows->png);
}

static int nearest(int left, int up, int corner)
{
    int from_left = abs(up - corner), from_up = abs(left - corner);
    int from_corner = abs(left + up - 2 * corner);

    if (from_left <= from_up && from_left <= from_corner)
        return left;
    return from_up <= from_corner ? up : corner;
}

/* The filters that need the pixel up and to the left. The row before is
 * overwritten on the way, so that pixel is kept aside. */
static void add_nearest(struct png_rows *rows, const uint8_t *data, uint32_t count)
{
    uint8_t *to = rows->bytes + rows->position;
    int corner = rows->corner_position;

    for (uint32_t i = 0; i < count; i++, to++)
    {
        int up = *to;
        *to = data[i] + nearest(to[-rows->pixel_size], up, rows->corner[corner]);
        rows->corner[corner] = up;
        if (++corner == rows->pixel_size)
            corner = 0;
    }
    rows->corner_position = corner;
}

static void add_bytes(struct png_rows *rows, const uint8_t *data, uint32_t count)
{
    uint8_t *to = rows->bytes + rows->position;
    const uint8_t *left = to - rows->pixel_size;

    switch (rows->filter)
    {
    case FILTER_LEFT:
        for (uint32_t i = 0; i < count; i++)
            to[i] = data[i] + left[i];
        break;
    case FILTER_UP:
        for (uint32_t i = 0; i < count; i++)
            to[i] += data[i];
        break;
    case FILTER_AVERAGE:
        for (uint32_t i = 0; i < count; i++)
            to[i] = data[i] + (left[i] + to[i]) / 2;
        break;
    case FILTER_NEAREST:
        add_nearest(rows, data, count);
        break;
    default:
        rb->memcpy(to, data, count);
        break;
    }
    rows->position += count;
}

uint32_t png_rows_write(const void *data, uint32_t size, void *context)
{
    struct png_rows *rows = context;
    const uint8_t *next = data, *end = next + size;

    while (next < end)
    {
        if (!rows->in_row)
        {
            start_row(rows, *next++);
            continue;
        }
        uint32_t count = MIN((uint32_t)(end - next), rows->row_size - rows->position);
        add_bytes(rows, next, count);
        next += count;
        if (rows->position == rows->row_size && !finish_row(rows))
            return 0;
    }
    return size;
}

/* ---- Pixels -------------------------------------------------------------------------- */

/* A sample of up to 8 bits. */
static int small_sample(const struct png_rows *rows, int index)
{
    int depth = rows->png->depth, bit = index * depth;
    return rows->bytes[bit / 8] >> (8 - depth - bit % 8) & ((1 << depth) - 1);
}

static bool is_clear(const struct png_rows *rows, int index, int samples)
{
    const struct png_file *png = rows->png;

    for (int i = index * samples, channel = 0; channel < samples; i++, channel++)
    {
        int value = png->depth == 16 ? rows->bytes[2 * i] << 8 | rows->bytes[2 * i + 1]
                                     : small_sample(rows, i);
        if (value != png->clear_color[channel])
            return false;
    }
    return true;
}

struct png_color png_row_pixel(const struct png_rows *rows, int index)
{
    const struct png_file *png = rows->png;
    /* Of a 16 bit sample the first byte will do. */
    int size = png->depth == 16 ? 2 : 1;
    const uint8_t *from;
    int gray;

    switch (png->colors)
    {
    case PNG_PALETTE:
        return png->palette[small_sample(rows, index)];
    case PNG_RGBA:
        from = rows->bytes + 4 * index * size;
        return (struct png_color){ from[0], from[size], from[2 * size], from[3 * size] };
    case PNG_GRAY_ALPHA:
        from = rows->bytes + 2 * index * size;
        return (struct png_color){ from[0], from[0], from[0], from[size] };
    case PNG_RGB:
        from = rows->bytes + 3 * index * size;
        return (struct png_color){ from[0], from[size], from[2 * size],
                                   png->has_clear_color && is_clear(rows, index, 3) ? 0 : 255 };
    default:
        gray = png->depth == 16 ? rows->bytes[2 * index]
                                : small_sample(rows, index) * 255 / ((1 << png->depth) - 1);
        return (struct png_color){ gray, gray, gray,
                                   png->has_clear_color && is_clear(rows, index, 1) ? 0 : 255 };
    }
}
