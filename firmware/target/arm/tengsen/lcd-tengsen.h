/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LCD_TENGSEN_H
#define LCD_TENGSEN_H

#include <stdint.h>

/* Each player's panel set-up (tengsen/<player>/lcd-<player>.c), sent by
 * lcd-tengsen.c after the reset: { command, length, parameters }, 0-ended.
 * A sleep-out (0x11) in it is followed by the panel's 120 ms settling.
 * Afterwards lcd-tengsen.c clears the panel's memory and turns it on. */
extern const uint8_t lcd_panel_init[];

#ifdef HAVE_UI_TRANSITIONS
/* The refresh that set-up gives, in us, measured: animations time their
 * frames from it, and from TE's edges once they come (a few percent off) */
extern const unsigned long lcd_panel_refresh_us;
#endif

#ifdef HAVE_LCD_VSCROLL_SWITCH
/* Commands as lcd_panel_init's, for lcd_vscroll_set_way() */
extern const uint8_t lcd_panel_normal[], lcd_panel_fast[];
#endif

#ifdef HAVE_DEVLOG
/* Dev builds: one command and its parameters to the panel, between frames
 * (dev shell `panel`: frame-rate experiments). Returns the refresh after
 * it: TE's period over 0.2 s, in us (0: no TE). */
unsigned long lcd_dev_command(uint8_t cmd, const uint8_t *param, int len);
/* LEN bytes the panel returns for CMD, between frames, with the bus timing
 * TIMING (LARK_LCD_CPU_CLK; 0: the panel's own) for the read (dev shell
 * `panel read`: the panel's ID) */
void lcd_dev_read(uint8_t cmd, uint8_t *out, int len, uint32_t timing);
#endif

#endif /* LCD_TENGSEN_H */
