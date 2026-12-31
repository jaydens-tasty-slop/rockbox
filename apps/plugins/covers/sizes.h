/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The two sizes every picture is kept in, and the memory they take. */
#ifndef COVERS_SIZES_H
#define COVERS_SIZES_H

#include "plugin.h"

/* Multiples of 8. The large one is in front on the shelf, and three small
 * ones stand side by side in the grid. */
#if defined(HAVE_LCD_PALETTE)
#define LARGE_SIDE 96       /* drawing with few colours takes memory too */
#elif LCD_WIDTH >= 240 && defined(HAVE_TOUCH_GESTURES) && \
      PLUGIN_BUFFER_SIZE <= 0x20000
#define LARGE_SIDE 112      /* the edges' swipes take memory too */
#elif LCD_WIDTH >= 240
#define LARGE_SIDE 128
#else
#define LARGE_SIDE 80
#endif
#define SMALL_SIDE (LARGE_SIDE / 2)

/* half a byte a pixel (block_picture.h) */
#define PICTURE_BYTES(side) ((side) * (side) / 2)
#define LARGE_BYTES PICTURE_BYTES(LARGE_SIDE)
#define SMALL_BYTES PICTURE_BYTES(SMALL_SIDE)

/* What Rockbox's JPEG decoder works in: its tables, three lines of the
 * scaler's and a row of the picture's blocks. Enough for any picture of at
 * least twice LARGE_SIDE; for a smaller one see picture_convert.c. */
#define WORK_BYTES (9 * 1024 + LARGE_SIDE * (3 * 16 + 2 * 8 * 3))

#endif
