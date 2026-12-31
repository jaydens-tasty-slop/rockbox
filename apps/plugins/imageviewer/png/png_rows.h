/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Turns unpacked png data into rows of pixels, one at a time. An interlaced
 * picture comes in seven passes, each a coarse picture of its own. */
#ifndef PNG_ROWS_H
#define PNG_ROWS_H

#include "png_file.h"

/* Where in the picture the pixels of a row are. */
struct png_row_place
{
    int x, x_step;
    int y;
    int count;
};

struct png_rows
{
    const struct png_file *png;
    /* Gets each row; false ends the unpacking. */
    bool (*take_row)(struct png_rows *rows, const struct png_row_place *place);

    uint8_t *bytes;                     /* the row, and what is left of the one before */
    uint32_t row_size;                  /* of the pass, without the filter's byte */
    uint32_t position;
    bool in_row;                        /* the filter's byte has been read */
    int filter;
    int pixel_size;                     /* bytes, at least 1 */
    uint8_t corner[8];                  /* the pixel up and to the left */
    int corner_position;
    int pass, pass_row;
    int finished;                       /* rows, in all passes */
};

/* The memory that one row takes, in bytes. */
uint64_t png_rows_memory(const struct png_file *png);
/* memory: png_rows_memory() bytes. take_row must be set. */
void png_rows_start(struct png_rows *rows, const struct png_file *png, void *memory);
/* A writer for inflate(). */
uint32_t png_rows_write(const void *data, uint32_t size, void *rows);

/* For take_row: pixel `index` of the row. */
struct png_color png_row_pixel(const struct png_rows *rows, int index);

#endif
