/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Boards of the yp3 target. Same SoC, bootloader, pads and power; they
 * differ in the panel, the key wiring and the card slot:
 *  - YP3: GC9106 panel, Up/Down on the ADC key ladder, Left/Right on
 *    GPIO3.12, centre key (power).
 *  - YP3-S and YP3-A: power slide switch, ST7735-type panel, all four
 *    directions on the key ladder (each board its own levels), GPIO3.12
 *    unused (YP3-S) or the card detect (YP3-A).
 * One board per build (-DYP3_VARIANT_S, -DYP3_VARIANT_A; neither: the
 * YP3). yp3_board() is a constant, so each build keeps only its board's
 * code and tables. */
#ifndef BOARD_YP3_H
#define BOARD_YP3_H

enum yp3_board {
    YP3_BOARD_YP3,
    YP3_BOARD_YP3S,
    YP3_BOARD_YP3A,
};

static inline enum yp3_board yp3_board(void)
{
#if defined(YP3_VARIANT_A)
    return YP3_BOARD_YP3A;
#elif defined(YP3_VARIANT_S)
    return YP3_BOARD_YP3S;
#else
    return YP3_BOARD_YP3;
#endif
}

/* The two power-switch boards (ST7735-type panel, four-way key ladder). */
static inline int yp3_board_switch(void)
{
    return yp3_board() != YP3_BOARD_YP3;
}

#endif
