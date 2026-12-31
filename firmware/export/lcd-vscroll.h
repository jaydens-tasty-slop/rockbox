/* SPDX-License-Identifier: GPL-2.0-or-later */
/* lcd_vscroll() (lcd.h) on a MIPI DCS panel: which row of the panel's memory
 * holds which screen row, and what its two commands say. The bus and the
 * timing are the driver's. */
#ifndef LCD_VSCROLL_H
#define LCD_VSCROLL_H

#include <stdbool.h>
#include <stdint.h>
#include "system.h"
#include "lcd.h"

#define DCS_VSCROLL_AREA    0x33    /* rows fixed at the top, scrolled, fixed at the bottom */
#define DCS_VSCROLL_START   0x37    /* the memory row shown first of the scrolled ones */

/* Screen rows [top, top + rows) show their memory turned by off rows; rows 0:
 * never scrolled. The panel hasn't been told yet: a new area, which the whole
 * screen goes out with, in its new order; or a new first row. */
struct lcd_vscroll {
    int top, rows, off;
    bool area_new, first_new;
};

/* What lcd_vscroll() takes, but for a DY of 0 */
static inline bool lcd_vscroll_fits(int top, int height, int dy)
{
    return top >= 0 && height >= 2 && top + height <= LCD_HEIGHT &&
           dy < height && -dy < height;
}

/* Rows [TOP, TOP + HEIGHT) go up by DY */
static inline void lcd_vscroll_step(struct lcd_vscroll *vs, int top, int height,
                                    int dy)
{
    if (top != vs->top || height != vs->rows) {
        vs->top = top;
        vs->rows = height;
        vs->off = 0;
        vs->area_new = true;
    } else {
        vs->off = (vs->off + dy + height) % height;
    }
    vs->first_new = true;
}

/* Where the panel keeps screen row Y, and in *ROWS how many of the *ROWS from
 * there on follow it in its memory */
static inline int lcd_vscroll_place(const struct lcd_vscroll *vs, int y, int *rows)
{
    if (y < vs->top) {
        *rows = MIN(*rows, vs->top - y);
        return y;
    }
    if (y >= vs->top + vs->rows)
        return y;
    const int at = (y - vs->top + vs->off) % vs->rows;
    *rows = MIN(*rows, MIN(vs->rows - at, vs->top + vs->rows - y));
    return vs->top + at;
}

static inline void lcd_vscroll_be16(uint8_t *to, int value)
{
    to[0] = value >> 8;
    to[1] = value & 0xff;
}

/* The commands' values; the screen starts at row FIRST of the panel's MEMORY rows */
static inline void lcd_vscroll_area(const struct lcd_vscroll *vs, uint8_t to[6],
                                    int first, int memory)
{
    lcd_vscroll_be16(to, first + vs->top);
    lcd_vscroll_be16(to + 2, vs->rows);
    lcd_vscroll_be16(to + 4, memory - first - vs->top - vs->rows);
}

static inline void lcd_vscroll_start(const struct lcd_vscroll *vs, uint8_t to[2],
                                     int first)
{
    lcd_vscroll_be16(to, first + vs->top + vs->off);
}

#ifdef HAVE_LCD_VSCROLL_SWITCH
void lcd_dev_place_sent(void);
#endif
#endif
