/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the drivers with lcd_vscroll() (lcd.h) share, beside lcd-vscroll.h */
#include "config.h"
#include "system.h"
#include "lcd.h"
#include "lcd-vscroll.h"
#include <stdlib.h>
#include <string.h>

extern struct frame_buffer_t lcd_framebuffer_default;

/* lcd_vscroll()'s move in the framebuffer: rows [top, top + height) go up
 * by dy (down if negative); the rows that come in keep what they held */
void lcd_vscroll_framebuffer(int top, int height, int dy)
{
    /* in blocks of |dy| rows, each a memcpy (a block never overlaps the one
     * it goes to): memmove may go a byte at a time (the SL6801's took
     * 4.4 ms for a list's rows; a memcpy a row, 2.2) */
#ifdef HAVE_LCD_PALETTE
    const size_t row = LCD_FBWIDTH;
#else
    const size_t row = LCD_WIDTH * sizeof(fb_data);
#endif
    unsigned char *rows = (unsigned char *)lcd_framebuffer_default.data + row * top;
    const int n = abs(dy);
    if (dy > 0)
        for (int y = 0; y < height - dy; y += n)
            memcpy(rows + row * y, rows + row * (y + n),
                   row * MIN(n, height - dy - y));
    else
        for (int y = height - n; y > 0; y -= n)
        {
            const int k = MIN(n, y);
            memcpy(rows + row * (y - k + n), rows + row * (y - k), row * k);
        }
}

#ifdef HAVE_LCD_VSCROLL_SWITCH
int lcd_vscroll_way = LCD_VSCROLL_WAY;
int lcd_dev_place, lcd_dev_places;

/* Pixels go to the panel: a place of the list not counted yet goes with them */
void lcd_dev_place_sent(void)
{
    static int last;
    if (lcd_dev_place != last) {
        last = lcd_dev_place;
        lcd_dev_places++;
    }
}
#endif
