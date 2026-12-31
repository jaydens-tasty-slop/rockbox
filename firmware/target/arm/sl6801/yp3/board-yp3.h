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
 *  - YP3-A3: the MP230 (rockbox issues 42 and 73) and the K177 (rockbox
 *    issue 71), wired like the YP3-A and like each other as far as their
 *    stock firmware shows (F-0301, F-0302, F-0353), behind another boot
 *    loader and partition table. They have an image of their own
 *    (YP3_LAYOUT_12000, sl6801.h), which knows these two only: named by the
 *    installer's flag, else by the stock build, else taken for an MP230. No
 *    unit has run it yet.
 * One image runs on all the others: the panel driver detects the board before
 * its first start (lcd-yp3.c), before anything else asks. -DYP3_VARIANT_S or
 * -DYP3_VARIANT_A fixes the board at build time instead (bring-up), and
 * keeps only that board's code and tables. */
#ifndef BOARD_YP3_H
#define BOARD_YP3_H

#include <stdbool.h>
#include <stdint.h>

enum yp3_board {
    YP3_BOARD_YP3,
    YP3_BOARD_YP3S,
    YP3_BOARD_YP3A,
    YP3_BOARD_YP3V,
    YP3_BOARD_YP3C,
    YP3_BOARD_YP3A2,
#ifdef YP3_LAYOUT_12000
    YP3_BOARD_MP230,
    YP3_BOARD_K177,
#endif
};

/* yp3_board_is_known(): whether a known stock build names the board (not
 * a pick or a measurement, which may be wrong) and its cell is no unknown
 * one; only then does it charge at its own current. */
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

/* What told the board at start, and what the flash holds now, for
 * System > Debug > View HW info (lcd-yp3.c). */
enum yp3_board_source {
    YP3_SOURCE_FLAG,        /* the installer's board flag */
    YP3_SOURCE_STOCK,       /* a stock build the list knows */
    YP3_SOURCE_BOOT,        /* the YP3-V's boot loader, or the YP3-A3's */
    YP3_SOURCE_MEASURED,    /* the key ladder and the panel's TE */
};
struct yp3_board_flag {
    const char *ignored;    /* NULL: in use; else why not ("none": no flag) */
    unsigned version;
    unsigned how;           /* 1 stock build, 2 key test, 3 app pick, 4 CLI */
    uint32_t firm_len;      /* the table's FIRM length when written */
    char id[17];
};
struct yp3_board_info {
    enum yp3_board_source source;
    int listed;             /* the board the list names for the table, or -1 */
    uint32_t table_len;     /* the table's FIRM length, 0 without one */
    struct yp3_board_flag flag;
};
void yp3_board_info(struct yp3_board_info *info);
#endif

/* The charge current the board gets, mA (power-yp3.c). */
unsigned yp3_charge_current_ma(void);

/* The YP3-A, and the YP3-A3, which has its panel and keys */
#ifdef YP3_LAYOUT_12000
#define YP3_BOARD_LIKE_A(b) ((b) == YP3_BOARD_YP3A || \
                             (b) == YP3_BOARD_MP230 || (b) == YP3_BOARD_K177)
#else
#define YP3_BOARD_LIKE_A(b) ((b) == YP3_BOARD_YP3A)
#endif

/* The YP3-S and YP3-A (panels in BGR order, inversion off) */
static inline int yp3_board_switch(void)
{
    return yp3_board() == YP3_BOARD_YP3S || YP3_BOARD_LIKE_A(yp3_board());
}

/* An ST7735-type panel, not the YP3's GC9106: its image starts at column 0,
 * row 0, and it sleeps on the plain commands. */
static inline bool yp3_board_st7735(void)
{
    return yp3_board_switch() || yp3_board() == YP3_BOARD_YP3A2;
}

#endif
