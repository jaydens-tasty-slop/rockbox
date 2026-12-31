/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "png_file.h"

#define SIGNATURE_SIZE  8
#define HEADER_SIZE     13
#define CHECKSUM_SIZE   4
#define CHUNK_NAME(a, b, c, d) ((uint32_t)(a) << 24 | (b) << 16 | (c) << 8 | (d))

struct chunk
{
    uint32_t size;
    uint32_t name;
};

static uint32_t get32(const uint8_t *from)
{
    return (uint32_t)from[0] << 24 | from[1] << 16 | from[2] << 8 | from[3];
}

static bool read_exactly(struct png_file *png, void *to, uint32_t size)
{
    return rb->read(png->file, to, size) == (ssize_t)size;
}

/* False at the end, or if the chunk says it goes on past it. Only the data may:
 * what there is of a cut off picture can be shown. */
static bool next_chunk(struct png_file *png, struct chunk *chunk)
{
    uint8_t bytes[8];

    if (!read_exactly(png, bytes, sizeof(bytes)))
        return false;
    chunk->size = get32(bytes);
    chunk->name = get32(bytes + 4);
    uint32_t place = rb->lseek(png->file, 0, SEEK_CUR);
    if (place > png->end)
        return false;
    if (chunk->name == CHUNK_NAME('I', 'D', 'A', 'T'))
        chunk->size = MIN(chunk->size, png->end - place);
    return chunk->size <= png->end - place;
}

static bool skip(struct png_file *png, uint32_t size)
{
    return rb->lseek(png->file, size, SEEK_CUR) >= 0;
}

/* ---- What comes before the data -------------------------------------------------- */

static bool is_known_depth(const struct png_file *png)
{
    switch (png->depth)
    {
    case 1: case 2: case 4:
        return png->colors == PNG_GRAY || png->colors == PNG_PALETTE;
    case 8:
        return true;
    case 16:
        return png->colors != PNG_PALETTE;
    default:
        return false;
    }
}

static int samples_in_pixel(enum png_colors colors)
{
    switch (colors)
    {
    case PNG_GRAY: case PNG_PALETTE: return 1;
    case PNG_GRAY_ALPHA: return 2;
    case PNG_RGB: return 3;
    case PNG_RGBA: return 4;
    default: return 0;
    }
}

static bool read_header(struct png_file *png)
{
    uint8_t bytes[HEADER_SIZE];
    struct chunk chunk;

    if (!next_chunk(png, &chunk) || chunk.name != CHUNK_NAME('I', 'H', 'D', 'R')
        || chunk.size != HEADER_SIZE || !read_exactly(png, bytes, HEADER_SIZE))
        return false;
    uint32_t width = get32(bytes), height = get32(bytes + 4);
    png->depth = bytes[8];
    png->colors = bytes[9];
    png->interlaced = bytes[12];
    png->pixel_bits = png->depth * samples_in_pixel(png->colors);
    if (!width || !height || width > INT32_MAX || height > INT32_MAX
        || !png->pixel_bits || !is_known_depth(png) || bytes[12] > 1)
        return false;
    png->width = width;
    png->height = height;
    return skip(png, CHECKSUM_SIZE);
}

static bool read_palette(struct png_file *png, uint32_t size)
{
    uint8_t color[3];

    if (size > 3 * ARRAYLEN(png->palette) || size % 3)
        return false;
    for (uint32_t i = 0; i < size / 3; i++)
    {
        if (!read_exactly(png, color, sizeof(color)))
            return false;
        png->palette[i].red = color[0];
        png->palette[i].green = color[1];
        png->palette[i].blue = color[2];
    }
    return true;
}

static bool read_transparency(struct png_file *png, uint32_t size)
{
    uint8_t bytes[256];
    uint32_t samples = samples_in_pixel(png->colors);

    if (size > sizeof(bytes) || !read_exactly(png, bytes, size))
        return false;
    if (png->colors == PNG_PALETTE)
    {
        for (uint32_t i = 0; i < size; i++)
            png->palette[i].alpha = bytes[i];
        return true;
    }
    if (png->colors == PNG_GRAY_ALPHA || png->colors == PNG_RGBA || size != 2 * samples)
        return true;                    /* it makes no sense there, or as it is */
    png->has_clear_color = true;
    for (uint32_t i = 0; i < samples; i++)
        png->clear_color[i] = bytes[2 * i] << 8 | bytes[2 * i + 1];
    return true;
}

static bool read_up_to_data(struct png_file *png)
{
    struct chunk chunk;

    while (next_chunk(png, &chunk))
    {
        if (chunk.name == CHUNK_NAME('I', 'D', 'A', 'T'))
            return true;

        uint32_t next = rb->lseek(png->file, 0, SEEK_CUR) + chunk.size + CHECKSUM_SIZE;
        bool sound = true;

        if (chunk.name == CHUNK_NAME('P', 'L', 'T', 'E'))
            sound = read_palette(png, chunk.size);
        else if (chunk.name == CHUNK_NAME('t', 'R', 'N', 'S'))
            sound = read_transparency(png, chunk.size);
        if (!sound || rb->lseek(png->file, next, SEEK_SET) != (off_t)next)
            return false;
        png->data_place = next;
    }
    return false;
}

static bool read_facts(struct png_file *png)
{
    static const uint8_t signature[SIGNATURE_SIZE] = {
        0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    uint8_t bytes[SIGNATURE_SIZE];

    if (!read_exactly(png, bytes, sizeof(bytes)) || rb->memcmp(bytes, signature, sizeof(bytes))
        || !read_header(png))
        return false;
    png->data_place = rb->lseek(png->file, 0, SEEK_CUR);
    return read_up_to_data(png);
}

bool png_file_open(struct png_file *png, const char *path, uint32_t offset, uint32_t size)
{
    rb->memset(png, 0, sizeof(*png));
    for (int i = 0; i < (int)ARRAYLEN(png->palette); i++)
        png->palette[i].alpha = 255;
    png->file = rb->open(path, O_RDONLY);
    if (png->file < 0)
        return false;
    uint32_t file_size = rb->ffilesize(png->file);
    png->end = size && offset < file_size ? offset + MIN(size, file_size - offset) : file_size;
    bool sound = rb->lseek(png->file, offset, SEEK_SET) == (off_t)offset && read_facts(png);
    png_file_close(png);
    return sound;
}

void png_file_close(struct png_file *png)
{
    if (png->file >= 0)
        rb->close(png->file);
    png->file = -1;
}

/* ---- The data ---------------------------------------------------------------------- */

bool png_start_data(struct png_file *png, const char *path)
{
    struct chunk chunk;

    png->file = rb->open(path, O_RDONLY);
    if (png->file < 0)
        return false;
    if (rb->lseek(png->file, png->data_place, SEEK_SET) == (off_t)png->data_place
        && next_chunk(png, &chunk))
    {
        png->chunk_left = chunk.size;
        return true;
    }
    png_file_close(png);
    return false;
}

/* The data can be cut into chunks anywhere, and a chunk can be empty. */
static bool find_more_data(struct png_file *png)
{
    struct chunk chunk;

    while (!png->chunk_left)
    {
        if (!skip(png, CHECKSUM_SIZE) || !next_chunk(png, &chunk)
            || chunk.name != CHUNK_NAME('I', 'D', 'A', 'T'))
            return false;
        png->chunk_left = chunk.size;
    }
    return true;
}

uint32_t png_read_data(void *to, uint32_t size, void *context)
{
    struct png_file *png = context;

    uint32_t filled = 0;

    /* A chunk can be as small as a byte, and inflate() wants more at a time. */
    while (filled < size && find_more_data(png))
    {
        ssize_t got = rb->read(png->file, (uint8_t *)to + filled,
                               MIN(size - filled, png->chunk_left));
        if (got <= 0)
            break;
        png->chunk_left -= got;
        filled += got;
    }
    return filled;
}
