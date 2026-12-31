/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef QR_GRID_H
#define QR_GRID_H
/* Where the cells of a QR code lie on a picture whose capstones, the three
 * squares in the code's corners, have been found */

#include "quirc/quirc.h"

/* Three capstones that may belong to one code */
struct qr_corners {
    struct quirc_point top_left, top_right, bottom_left; /* their middles */
    int cell;                   /* a cell's side, about */
    int badness;                /* how far from a square's corners */
};

/* The likeliest first; returns how many */
int qr_find_corners(const struct quirc *q, struct qr_corners *found,
                    int most);

/* Reads the cells. attempt: 0 is the likeliest way to lay a grid between
 * the corners; false: there is no such attempt. */
#define QR_MOST_ATTEMPTS 3
bool qr_read_cells(const struct quirc *q, const struct qr_corners *corners,
                   int attempt, struct quirc_code *code);

#endif
