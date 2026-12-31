/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The tables of the JPEG standard (ITU T.81, annex K), and what the encoder
 * works out from them once. */
#ifndef CAMERA_JPEG_TABLES_H
#define CAMERA_JPEG_TABLES_H

#include "plugin.h"

enum { JPEG_LUMA, JPEG_CHROMA, JPEG_KINDS };

/* The place of coefficient n of the file in an 8x8 block */
extern const uint8_t jpeg_zigzag[64];
/* Quantizer steps for quality 50, in rows */
extern const uint8_t jpeg_steps[JPEG_KINDS][64];

struct jpeg_huffman {
    uint8_t lengths[16];                /* codes of 1..16 bits */
    uint8_t count;
    const uint8_t *symbols;
};
extern const struct jpeg_huffman jpeg_dc_huffman[JPEG_KINDS];
extern const struct jpeg_huffman jpeg_ac_huffman[JPEG_KINDS];

/* The codes by symbol: the length in the top byte, the code below */
extern uint32_t jpeg_dc_codes[JPEG_KINDS][12];
extern uint32_t jpeg_ac_codes[JPEG_KINDS][256];

/* RGB565 to brightness: the sum of a pixel's two bytes' values, less 128,
 * times JPEG_SAMPLE_SCALE */
#define JPEG_SAMPLE_SCALE 4
extern int16_t jpeg_luma_high[256], jpeg_luma_low[256];

void jpeg_tables_init(void);

#endif
