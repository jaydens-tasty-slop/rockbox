/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Boards of the yp3 target. Same SoC, bootloader, pads and power; they
 * differ in the panel, the key wiring and the card slot:
 *  - YP3: GC9106 panel, Up/Down on the ADC key ladder, Left/Right on
 *    GPIO3.12, centre key (power).
 *  - YP3-S and YP3-A: power slide switch, ST7735-type panel, all four
 *    directions on the key ladder (each board its own levels), GPIO3.12
 *    unused (YP3-S) or the card detect (YP3-A).
 *  - YP3-V ("MP3-01F"): the YP3's panel and power, a power key on the PMU;
 *    Vol+, Vol-, Up and the centre key on the key ladder, Down, Left and
 *    Right on a second ladder (ADC channel 0, GPIO1.30, the others'
 *    amplifier enable); its amplifier enable on GPIO1.6.
 * One image runs on all four: the panel driver detects the board before
 * its first start (lcd-yp3.c), before anything else asks. -DYP3_VARIANT_S or
 * -DYP3_VARIANT_A fixes the board at build time instead (bring-up), and
 * keeps only that board's code and tables. */
#ifndef BOARD_YP3_H
#define BOARD_YP3_H

#include <stdbool.h>

enum yp3_board {
    YP3_BOARD_YP3,
    YP3_BOARD_YP3S,
    YP3_BOARD_YP3A,
    YP3_BOARD_YP3V,
};

/* yp3_board_is_known(): whether a known stock build names the board (not
 * a pick or a measurement, which may be wrong); only then does it charge
 * at its own current. */
#if defined(YP3_VARIANT_A) || defined(YP3_VARIANT_S)
static inline enum yp3_board yp3_board(void)
{
#if defined(YP3_VARIANT_A)
    return YP3_BOARD_YP3A;
#else
    return YP3_BOARD_YP3S;
#endif
}
static inline bool yp3_board_is_known(void) { return true; }
#elif defined(SIMULATOR)
static inline enum yp3_board yp3_board(void)
{
#ifdef YP3_SIM_BOARD
    return YP3_SIM_BOARD;               /* e.g. -DYP3_SIM_BOARD=YP3_BOARD_YP3V */
#else
    return YP3_BOARD_YP3;               /* nothing to detect */
#endif
}
static inline bool yp3_board_is_known(void) { return true; }
#else
extern enum yp3_board yp3_board_id;     /* lcd-yp3.c; YP3 until detected */
extern bool yp3_board_known;            /* lcd-yp3.c */
static inline enum yp3_board yp3_board(void)
{
    return yp3_board_id;
}
static inline bool yp3_board_is_known(void)
{
    return yp3_board_known;
}
#endif

/* The two power-switch boards (ST7735-type panel, four-way key ladder). */
static inline int yp3_board_switch(void)
{
    return yp3_board() == YP3_BOARD_YP3S || yp3_board() == YP3_BOARD_YP3A;
}

#endif
