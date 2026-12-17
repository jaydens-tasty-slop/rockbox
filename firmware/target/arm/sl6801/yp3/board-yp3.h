/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Boards of the yp3 target. Same SoC, bootloader, pads and power; they
 * differ in the panel, the key wiring and the card slot:
 *  - YP3: GC9106 panel, Up/Down on the ADC key ladder, Left/Right on
 *    GPIO3.12, centre key (power).
 *  - YP3-S and YP3-A: power slide switch, ST7735-type panel, all four
 *    directions on the key ladder (each board its own levels), GPIO3.12
 *    unused (YP3-S) or the card detect (YP3-A).
 * One image runs on all three: the panel driver detects the board at its
 * first start (lcd-yp3.c), before anything else asks. -DYP3_VARIANT_S or
 * -DYP3_VARIANT_A fixes the board at build time instead (bring-up), and
 * keeps only that board's code and tables. */
#ifndef BOARD_YP3_H
#define BOARD_YP3_H

enum yp3_board {
    YP3_BOARD_YP3,
    YP3_BOARD_YP3S,
    YP3_BOARD_YP3A,
};

#if defined(YP3_VARIANT_A) || defined(YP3_VARIANT_S)
static inline enum yp3_board yp3_board(void)
{
#if defined(YP3_VARIANT_A)
    return YP3_BOARD_YP3A;
#else
    return YP3_BOARD_YP3S;
#endif
}
#elif defined(SIMULATOR)
static inline enum yp3_board yp3_board(void)
{
    return YP3_BOARD_YP3;               /* nothing to detect */
}
#else
extern enum yp3_board yp3_board_id;     /* lcd-yp3.c; YP3 until detected */
static inline enum yp3_board yp3_board(void)
{
    return yp3_board_id;
}
#endif

/* The two power-switch boards (ST7735-type panel, four-way key ladder). */
static inline int yp3_board_switch(void)
{
    return yp3_board() != YP3_BOARD_YP3;
}

#endif
