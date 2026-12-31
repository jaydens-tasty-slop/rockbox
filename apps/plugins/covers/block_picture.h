/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Pictures in half a byte a pixel. Each block of 4 x 4 pixels has two colours,
 * and each pixel is one of them or one of two steps between. A quarter of the
 * memory and of the reading time of RGB565, and quick to draw at any size. */
#ifndef COVERS_BLOCK_PICTURE_H
#define COVERS_BLOCK_PICTURE_H

#include "sizes.h"

#define BLOCK_SIDE 4
#define BLOCKS_ACROSS_MAX (LARGE_SIDE / BLOCK_SIDE)

/* RGB565, whatever the LCD's own pixels are */
typedef uint16_t rgb565;

static inline rgb565 rgb565_pack(int red, int green, int blue)
{
    return (red >> 3) << 11 | (green >> 2) << 5 | blue >> 3;
}

struct block {
    rgb565 colors[2];
    uint32_t steps;             /* two bits a pixel, the first ones lowest */
};

/* `side` pixels in each of four rows become side / 4 blocks */
void blocks_encode(struct block *blocks, const rgb565 *rows, int side);

/* Drawing: the pixels of a picture's rows, each mixed with a background */
struct block_reader {
    const struct block *blocks;
    int side;
    rgb565 background;
    int background_part;        /* of 32 */
    /* the reader's own */
    int row_of_blocks;
    rgb565 colors[BLOCKS_ACROSS_MAX][4];
};
void block_reader_begin(struct block_reader *reader,
                        const struct block *blocks, int side,
                        rgb565 background, int background_part);
void block_reader_row(struct block_reader *reader, int y, rgb565 *pixels);

#endif
