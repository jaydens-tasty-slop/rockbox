/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef QR_DRAW_H
#define QR_DRAW_H
/* QR codes from a file, and pictures of them as a camera would take them */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define MOST_CELLS 177

struct qr_code {
    char text[1300];
    int cells;                  /* a side */
    bool dark[MOST_CELLS][MOST_CELLS];
};

struct shot {
    double pixels;              /* per cell, in the middle of the code */
    double turn, tilt;          /* degrees */
    double tilt_towards;        /* the direction it's tilted in, degrees */
    double shift_x, shift_y;    /* pixels from the picture's middle */
    double blur;                /* pixels: a Gauss curve's sigma */
    double noise;               /* the same, in steps of 255 */
    double uneven;              /* 0..1: how much darker the dark side is */
    double black, white;        /* what the code's cells look like, 0..255 */
    bool light_on_dark;
    int seed;
};

extern const struct shot plain_shot;

/* The next code in the file, false at its end */
bool qr_code_read(FILE *file, struct qr_code *code);
void qr_draw(const struct qr_code *code, const struct shot *shot,
             uint8_t *picture, int width, int height);

#endif
