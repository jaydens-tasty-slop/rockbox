/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For the simulated camera, and for a photo's thumbnail: baseline JPEG,
 * 4:2:0, the standard Huffman tables, integers only. The picture comes in
 * strips from the top, so it never has to be in memory as a whole:
 *
 *     jpeg_begin(&encoder, &output, &picture);
 *     jpeg_add_rows(&encoder, pixels, stride, JPEG_STRIP);    (again...)
 *     ok = jpeg_end(&encoder);
 */
#ifndef CAMERA_JPEG_ENCODER_H
#define CAMERA_JPEG_ENCODER_H

#include "plugin.h"

/* Every strip but the last has a multiple of so many rows */
#define JPEG_STRIP 16

/* The smallest buffer an output can have */
#define JPEG_LEAST_OUTPUT 4096

/* Where the bytes go */
struct jpeg_output {
    uint8_t *buffer;
    size_t size, used;
    /* The buffer is full: write its `used` bytes somewhere; false: that
     * failed. NULL: the whole file has to fit in the buffer. */
    bool (*flush)(struct jpeg_output *output);
    bool failed;
};

struct jpeg_picture {
    int width, height;                  /* 1..65535 */
    int quality;                        /* 1..100 */
};

struct jpeg_quantizer {
    uint8_t steps[64];                  /* in zigzag order, for the file */
    int32_t factors[64];                /* 2^32 / (step * the DCT's scale) */
    const uint32_t *dc_codes, *ac_codes;
};

struct jpeg_encoder {
    struct jpeg_output *output;
    int width, height, rows_done;
    struct jpeg_quantizer luma, chroma;
    int last_dc[3];
    /* bits not yet in the output, the first at the top */
    uint32_t bits;
    int free_bits;
};

void jpeg_begin(struct jpeg_encoder *encoder, struct jpeg_output *output,
                const struct jpeg_picture *picture);
/* `stride`: pixels from one row to the next */
void jpeg_add_rows(struct jpeg_encoder *encoder, const fb_data *pixels,
                   int stride, int rows);
/* false: it didn't fit, or a flush failed */
bool jpeg_end(struct jpeg_encoder *encoder);

#endif
