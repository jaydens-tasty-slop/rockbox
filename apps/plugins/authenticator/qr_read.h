/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef QR_READ_H
#define QR_READ_H
/* The text of a QR code on a grey picture */

#include "qr_grid.h"

#define QR_MOST_SIDE QUIRC_MAX_SIDE
#define QR_LEAST_SIDE 40
#define QR_BLOCK 8              /* pixels: each gets a threshold of its own */
/* what a picture may have, for the thresholds: 640x480 and more */
#define QR_MOST_BLOCKS 6000

/* A plugin's stack is too small for these, and they hold a secret: clear
 * them, and the picture, when no more is to be read. */
struct qr_work {
    union {
        struct quirc finder;
        struct {
            uint8_t thresholds[QR_MOST_BLOCKS];
            uint8_t rows[2][QR_MOST_SIDE];
        };
    };
    struct quirc_code code;
    struct quirc_data data;
    int side;                   /* pixels, about: of what looks most like a
                                 * code in the last picture; 0: nothing does */
};

/* Ways to look at a picture. A camera takes the next one for each of its
 * pictures; with a single picture each has its try. */
struct qr_look {
    bool light_on_dark;
    bool sharpen;               /* against a lens that isn't in focus; without
                                 * it more noise is borne */
};
#define QR_LOOKS 4
extern const struct qr_look qr_looks[QR_LOOKS];

/* Reads the code in a picture of width * height bytes, 0 for black, which is
 * overwritten. Codes that aren't `wanted` are passed over. go_on() is asked
 * every few milliseconds, false stops the search.
 * Returns the text, in *work, or NULL. *any: there was a code that could be
 * read, even if it wasn't wanted. */
const char *qr_read(struct qr_work *work, uint8_t *picture,
                    int width, int height, const struct qr_look *look,
                    bool (*wanted)(const char *text), bool (*go_on)(void),
                    bool *any);

#endif
