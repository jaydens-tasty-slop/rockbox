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
 *  - YP3-A2 (rockbox issue 65): a YP3-A from outside, but another board. The
 *    panel's reset is on GPIO1.4, with GPIO1.10 held low, its init list and
 *    its key ladder are its own (F-0324 to F-0326). No unit has run Rockbox
 *    yet. Only the flash names it: the installer's flag or its stock build,
 *    never a measurement.
 *  - YP3-T28M: 240x320 touch panel; Power, Vol+ and Vol- keys; no power
 *    switch.
 * One image runs on the first four: the panel driver detects the board
 * before its first start (lcd-yp3.c), before anything else asks.
 * -DYP3_VARIANT_S or -DYP3_VARIANT_A fixes the board at build time instead
 * (bring-up), and keeps only that board's code and tables. The T28M has
 * its own build (configure's yp3t28m; YP3_VARIANT_T28M): its LCD size and
 * memory layout differ. */
#ifndef BOARD_YP3_H
#define BOARD_YP3_H

#include "board-flag-yp3.h"
#include <stdbool.h>
#include <stdint.h>

enum yp3_board {
    YP3_BOARD_YP3,
    YP3_BOARD_YP3S,
    YP3_BOARD_YP3A,
    YP3_BOARD_YP3V,
    YP3_BOARD_YP3C,
    YP3_BOARD_YP3A2,
    YP3_BOARD_T28M,
};

#ifndef SIMULATOR
/* The stock firmware's length in the partition table at flash 0xd000, which
 * Rockbox never writes (from stock firmware: "FIRM", 0xe000, the length),
 * or 0 without that entry. It names the stock last installed. */
static inline uint32_t yp3_stock_firm_len(void)
{
    const volatile uint32_t *entry = (const volatile uint32_t *)0xc0d010u;  /* XIP */
    return entry[0] == 0x4d524946u && entry[1] == 0xe000u ? entry[2] : 0;
}
#endif

/* yp3_board_is_known(): whether a known stock build names the board (not
 * a pick or a measurement, which may be wrong) and its cell is no unknown
 * one; only then does it charge at its own current. */
#if defined(YP3_VARIANT_A) || defined(YP3_VARIANT_S) || \
    defined(YP3_VARIANT_T28M)
static inline enum yp3_board yp3_board(void)
{
#if defined(YP3_VARIANT_T28M)
    return YP3_BOARD_T28M;
#elif defined(YP3_VARIANT_A)
    return YP3_BOARD_YP3A;
#else
    return YP3_BOARD_YP3S;
#endif
}
#ifdef YP3_VARIANT_T28M
/* The YP3-T24M can be taken for this board and run its image: its stock
 * charges at 200 mA. Only the T28M's own stock length says it is one. */
#define STOCK_FIRM_LEN_T28M 0x1c7450u
static inline bool yp3_board_is_known(void)
{
    return yp3_stock_firm_len() == STOCK_FIRM_LEN_T28M;
}
#else
static inline bool yp3_board_is_known(void) { return true; }
#endif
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

/* What told the board at start, and what the flash holds now, for
 * System > Debug > View HW info (lcd-yp3.c). */
enum yp3_board_source {
    YP3_SOURCE_FLAG,        /* the installer's board flag */
    YP3_SOURCE_STOCK,       /* a stock build the list knows */
    YP3_SOURCE_BOOT,        /* the YP3-V's boot loader */
    YP3_SOURCE_MEASURED,    /* the key ladder and the panel's TE */
};
struct yp3_board_info {
    enum yp3_board_source source;
    int listed;             /* the board the list names for the table, or -1 */
    uint32_t table_len;     /* the table's FIRM length, 0 without one */
    struct board_flag flag;
};
void yp3_board_info(struct yp3_board_info *info);
#endif

static inline const char *yp3_board_name(enum yp3_board board)
{
    static const char *const names[] = { "YP3", "YP3-S", "YP3-A", "YP3-V",
        "YP3-C", "YP3-A2",
#ifdef YP3_VARIANT_T28M
        "YP3-T28M"
#endif
    };
    return names[board];
}

/* The charge current the board gets, mA (power-yp3.c). */
unsigned yp3_charge_current_ma(void);

/* The YP3-S and YP3-A (panels in BGR order, inversion off) */
static inline int yp3_board_switch(void)
{
    return yp3_board() == YP3_BOARD_YP3S || yp3_board() == YP3_BOARD_YP3A;
}

/* An ST7735-type panel, not the YP3's GC9106: its image starts at column 0,
 * row 0, and it sleeps on the plain commands. */
static inline bool yp3_board_st7735(void)
{
    return yp3_board_switch() || yp3_board() == YP3_BOARD_YP3A2;
}

#endif
