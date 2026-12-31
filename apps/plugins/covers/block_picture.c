/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "block_picture.h"
#include "lib/ui/ui_numbers.h"

#define PIXELS (BLOCK_SIDE * BLOCK_SIDE)

struct color { int part[3]; };      /* red, green, blue: all of 6 bits */

static struct color unpack(rgb565 pixel)
{
    return (struct color){ { (pixel >> 11) << 1, pixel >> 5 & 0x3f,
                             (pixel & 0x1f) << 1 } };
}

/* ---- encoding ---- */

/* The part (red, green or blue) that differs most within the block, and the
 * pixels at its two ends */
static void find_ends(const struct color *pixels, int *low, int *high)
{
    int widest = -1;

    for (int part = 0; part < 3; part++) {
        int least = 0, most = 0;

        for (int i = 1; i < PIXELS; i++) {
            if (pixels[i].part[part] < pixels[least].part[part])
                least = i;
            if (pixels[i].part[part] > pixels[most].part[part])
                most = i;
        }
        int width = pixels[most].part[part] - pixels[least].part[part];
        if (width > widest) {
            widest = width;
            *low = least;
            *high = most;
        }
    }
}

static int along(struct color from, struct color to, struct color direction)
{
    int sum = 0;

    for (int part = 0; part < 3; part++)
        sum += (to.part[part] - from.part[part]) * direction.part[part];
    return sum;
}

/* How far each pixel is from the low colour to the high one, 0 to 3 */
static uint32_t find_steps(const struct color *pixels, int low, int high)
{
    struct color direction;
    uint32_t steps = 0;

    for (int part = 0; part < 3; part++)
        direction.part[part] = pixels[high].part[part] -
                               pixels[low].part[part];
    int whole = along(pixels[low], pixels[high], direction);
    if (whole == 0)
        return 0;
    for (int i = PIXELS - 1; i >= 0; i--) {
        int step = (along(pixels[low], pixels[i], direction) * 6 + whole) /
                   (2 * whole);
        steps = steps << 2 | ui_clamp(step, 0, 3);
    }
    return steps;
}

static void encode_block(struct block *block, const rgb565 *rows, int side)
{
    struct color pixels[PIXELS];
    int low = 0, high = 0;

    for (int i = 0; i < PIXELS; i++)
        pixels[i] = unpack(rows[i / BLOCK_SIDE * side + i % BLOCK_SIDE]);
    find_ends(pixels, &low, &high);
    block->colors[0] = rows[low / BLOCK_SIDE * side + low % BLOCK_SIDE];
    block->colors[1] = rows[high / BLOCK_SIDE * side + high % BLOCK_SIDE];
    block->steps = find_steps(pixels, low, high);
}

void blocks_encode(struct block *blocks, const rgb565 *rows, int side)
{
    for (int i = 0; i < side / BLOCK_SIDE; i++)
        encode_block(&blocks[i], rows + i * BLOCK_SIDE, side);
}

/* ---- drawing ---- */

/* Red and blue in one number and green in another, so that two
 * multiplications mix a pixel */
static rgb565 mix(rgb565 from, rgb565 to, int part_of_32)
{
    uint32_t red_blue = (from & 0xf81f) * (32 - part_of_32) +
                        (to & 0xf81f) * part_of_32;
    uint32_t green = (from & 0x07e0) * (32 - part_of_32) +
                     (to & 0x07e0) * part_of_32;

    return (red_blue >> 5 & 0xf81f) | (green >> 5 & 0x07e0);
}

static void read_colors(struct block_reader *reader, int row_of_blocks)
{
    int across = reader->side / BLOCK_SIDE;
    const struct block *blocks = reader->blocks + row_of_blocks * across;

    reader->row_of_blocks = row_of_blocks;
    for (int i = 0; i < across; i++) {
        rgb565 *colors = reader->colors[i];

        colors[0] = blocks[i].colors[0];
        colors[3] = blocks[i].colors[1];
        if (reader->background_part) {
            colors[0] = mix(colors[0], reader->background,
                            reader->background_part);
            colors[3] = mix(colors[3], reader->background,
                            reader->background_part);
        }
        colors[1] = mix(colors[0], colors[3], 11);
        colors[2] = mix(colors[0], colors[3], 21);
    }
}

void block_reader_begin(struct block_reader *reader,
                        const struct block *blocks, int side,
                        rgb565 background, int background_part)
{
    reader->blocks = blocks;
    reader->side = side;
    reader->background = background;
    reader->background_part = background_part;
    reader->row_of_blocks = -1;
}

void block_reader_row(struct block_reader *reader, int y, rgb565 *pixels)
{
    int across = reader->side / BLOCK_SIDE;
    const struct block *block = reader->blocks + y / BLOCK_SIDE * across;

    if (y / BLOCK_SIDE != reader->row_of_blocks)
        read_colors(reader, y / BLOCK_SIDE);
    for (int i = 0; i < across; i++, block++) {
        const rgb565 *colors = reader->colors[i];
        uint32_t steps = block->steps >> y % BLOCK_SIDE * 8;

        *pixels++ = colors[steps & 3];
        *pixels++ = colors[steps >> 2 & 3];
        *pixels++ = colors[steps >> 4 & 3];
        *pixels++ = colors[steps >> 6 & 3];
    }
}
