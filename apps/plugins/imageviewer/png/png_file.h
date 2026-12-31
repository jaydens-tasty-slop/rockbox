/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The parts of a png file: its facts, its colors and its packed data. */
#ifndef PNG_FILE_H
#define PNG_FILE_H

#include "plugin.h"

struct png_color { uint8_t red, green, blue, alpha; };

enum png_colors { PNG_GRAY = 0, PNG_RGB = 2, PNG_PALETTE = 3, PNG_GRAY_ALPHA = 4, PNG_RGBA = 6 };

struct png_file
{
    int file;                           /* below 0: closed */
    uint32_t end;                       /* of the png in the file */
    uint32_t data_place;                /* its first chunk of data */
    uint32_t chunk_left;                /* of the data chunk being read */

    int width, height;
    int depth;                          /* bits in a sample */
    enum png_colors colors;
    int pixel_bits;
    bool interlaced;
    struct png_color palette[256];
    bool has_clear_color;               /* one color is transparent */
    uint16_t clear_color[3];
};

/* Reads what comes before the data. size 0: the file has nothing else in it.
 * False if this isn't a sound png file; the file is closed either way. */
bool png_file_open(struct png_file *png, const char *path, uint32_t offset, uint32_t size);

/* The packed data from its start: png_read_data() is a reader for inflate(). */
bool png_start_data(struct png_file *png, const char *path);
uint32_t png_read_data(void *to, uint32_t size, void *png);
void png_file_close(struct png_file *png);

#endif
