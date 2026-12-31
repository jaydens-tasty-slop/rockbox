/* quirc -- QR-code recognition library
 * Copyright (C) 2010-2012 Daniel Beer <dlbeer@gmail.com>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#ifndef QUIRC_H_
#define QUIRC_H_

/* quirc's parts as the Authenticator uses them. Changed for Rockbox: README
 * says how. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Codes up to 77x77 cells: 520 bytes, more than any account needs. Each
 * further version costs memory, and a camera needs more pixels for it. */
#define QUIRC_MAX_VERSION	15
#define QUIRC_MAX_GRID_SIZE	(QUIRC_MAX_VERSION * 4 + 17)
#define QUIRC_MAX_BITMAP	(((QUIRC_MAX_GRID_SIZE * QUIRC_MAX_GRID_SIZE) + 7) / 8)
/* The bytes of such a code with its correction, see quirc_version_db */
#define QUIRC_MAX_RAW		655
/* With digits only a code has more characters: those are refused */
#define QUIRC_MAX_PAYLOAD	800

/* Pictures of at most this many pixels a side */
#define QUIRC_MAX_SIDE		1024

/* The pixels of a picture that has been made black and white */
#define QUIRC_PIXEL_WHITE	0
#define QUIRC_PIXEL_BLACK	1
#define QUIRC_PIXEL_REGION	2	/* and up: black, and which region */

/* Places are in eighths of a pixel: a pixel's middle is at 4, 4 */
#define QUIRC_PART		8

struct quirc_point {
	int	x;
	int	y;
};

/************************************************************************
 * The search for capstones, the three squares in a code's corners
 */

#define QUIRC_MAX_REGIONS	254
#define QUIRC_MAX_CAPSTONES	32
/* A ring of a third of the picture's height that lies on its corner needs
 * two thirds of the height; a region that needs more is filled in part */
#define QUIRC_MAX_FILL		(QUIRC_MAX_SIDE * 2 / 3)

struct quirc_region {
	int16_t			x, y;		/* one of its pixels */
	uint32_t		count;
	uint32_t		sum_x, sum_y;
	bool			is_capstone;
};

struct quirc_capstone {
	struct quirc_point	center;
	int			cell;		/* a cell's side, in eighths too */
};

struct quirc_flood_fill_vars {
	int16_t			y;
	int16_t			right;
	int16_t			left_up;
	int16_t			left_down;
};

struct quirc {
	uint8_t			*pixels;
	int			w;
	int			h;

	int			num_regions;
	struct quirc_region	regions[QUIRC_MAX_REGIONS];

	int			num_capstones;
	struct quirc_capstone	capstones[QUIRC_MAX_CAPSTONES];

	struct quirc_flood_fill_vars flood_fill_vars[QUIRC_MAX_FILL];
};

/* Looks through the black and white picture in q->pixels, which gets the
 * regions' numbers */
void quirc_find_capstones(struct quirc *q);

/************************************************************************
 * The code's cells to text
 */

typedef enum {
	QUIRC_SUCCESS = 0,
	QUIRC_ERROR_INVALID_GRID_SIZE,
	QUIRC_ERROR_FORMAT_ECC,
	QUIRC_ERROR_DATA_ECC,
	QUIRC_ERROR_DATA_OVERFLOW,
	QUIRC_ERROR_DATA_UNDERFLOW
} quirc_decode_error_t;

struct quirc_code {
	/* The number of cells across in the QR-code. The cell bitmap
	 * is a bitmask giving the actual values of cells. If the cell
	 * at (x, y) is black, then the following bit is set:
	 *
	 *     cell_bitmap[i >> 3] & (1 << (i & 7))
	 *
	 * where i = (y * size) + x.
	 */
	int			size;
	uint8_t			cell_bitmap[QUIRC_MAX_BITMAP];
};

struct quirc_data {
	int			version;
	int			ecc_level;
	int			mask;

	/* The text, with a nul after it; it may contain others */
	uint8_t			payload[QUIRC_MAX_PAYLOAD];
	int			payload_len;

	/* The code's bytes, as they are read and then in order */
	uint8_t			raw[QUIRC_MAX_RAW];
	uint8_t			data[QUIRC_MAX_RAW];
};

quirc_decode_error_t quirc_decode(const struct quirc_code *code,
				  struct quirc_data *data);

/************************************************************************
 * QR-code version information database
 */

#define QUIRC_MAX_ALIGNMENT	4

struct quirc_rs_params {
	uint8_t			bs; /* Small block size */
	uint8_t			dw; /* Small data words */
	uint8_t			ns; /* Number of small blocks */
};

struct quirc_version_info {
	uint16_t		data_bytes;
	uint8_t			apat[QUIRC_MAX_ALIGNMENT];
	struct quirc_rs_params	ecc[4];
};

extern const struct quirc_version_info quirc_version_db[QUIRC_MAX_VERSION + 1];

#endif
