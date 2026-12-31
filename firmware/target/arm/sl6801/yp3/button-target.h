/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef YP3_BUTTON_TARGET_H
#define YP3_BUTTON_TARGET_H
#include <stdbool.h>
#include "config.h"     /* YP3_VARIANT_T28M, also where this header comes
                         * first (the plugin library's button helper) */
#if defined(YP3_VARIANT_T28M) || defined(D30_SL6806)
/* YP3-T28M and D30: the TS28's keypad (TS28_PAD, keymap-ts28.c), bit for bit as
 * tengsen/ts28/button-target.h. Its keys: Power sends BUTTON_BACK, Vol+
 * and Vol- their own. BUTTON_POWER, BUTTON_PLAY and BUTTON_MENU exist for
 * the keymap but no key sends them. */
#define BUTTON_POWER        0x00000001
#define BUTTON_BACK         0x00000002
#define BUTTON_PLAY         0x00000004
#define BUTTON_MENU         0x00000008
#define BUTTON_VOL_UP       0x00000010
#define BUTTON_VOL_DOWN     0x00000020

/* Touchscreen grid buttons (touchscreen.h, grid mode) */
#define BUTTON_TOPLEFT      0x00000040
#define BUTTON_TOPMIDDLE    0x00000080
#define BUTTON_TOPRIGHT     0x00000100
#define BUTTON_MIDLEFT      0x00000200
#define BUTTON_CENTER       0x00000400
#define BUTTON_MIDRIGHT     0x00000800
#define BUTTON_BOTTOMLEFT   0x00001000
#define BUTTON_BOTTOMMIDDLE 0x00002000
#define BUTTON_BOTTOMRIGHT  0x00004000

/* What generic code (and plugins written for touch) calls left and right */
#define BUTTON_LEFT         BUTTON_MIDLEFT
#define BUTTON_RIGHT        BUTTON_MIDRIGHT

/* The on-screen pad's buttons (button.h): as the TS28's, bits 15-24 and
 * Home on 30, the directions the grid cells */
#define BUTTON_PAD_SHIFT    15
#define BUTTON_PAD_HOME     0x40000000
#define BUTTON_PAD_UP       BUTTON_TOPMIDDLE
#define BUTTON_PAD_DOWN     BUTTON_BOTTOMMIDDLE
#define BUTTON_PAD_LEFT     BUTTON_MIDLEFT
#define BUTTON_PAD_RIGHT    BUTTON_MIDRIGHT

#define BUTTON_MAIN (BUTTON_POWER | BUTTON_BACK | BUTTON_PLAY | BUTTON_MENU | \
                     BUTTON_VOL_UP | BUTTON_VOL_DOWN)

/* Power held: Home at its first repeat (BACK|REPEAT), then power-off */
#define POWEROFF_BUTTON BUTTON_BACK
#define POWEROFF_COUNT  30
/* Power's tap locks with the screen out (HAVE_KEYLOCK_SCREEN_OFF) */
#define KEYLOCK_SCREEN_OFF_BUTTON BUTTON_BACK
#else
#define BUTTON_UP 0x01
#define BUTTON_DOWN 0x02
#define BUTTON_LEFT 0x04
#define BUTTON_RIGHT 0x08
#define BUTTON_SELECT 0x10
#if defined(SL6801_CHIP) && SL6801_CHIP == 6806
/* The YP4 and M7 have two more keys than the YP3 (Y4-F-0029, Y4-F-0108) */
#define BUTTON_MENU 0x20
#define BUTTON_BACK 0x40
#define BUTTON_MAIN 0x7f
#else
/* The YP3-V's volume keys and side Power key; no other board has them
 * (their PMU key is the centre, BUTTON_SELECT). */
#define BUTTON_VOL_UP 0x20
#define BUTTON_VOL_DOWN 0x40
#define BUTTON_POWER 0x80
#define BUTTON_MAIN 0xff
#endif
#endif
/* The PMU key (the centre, or the YP3-V's Power) held 3 s powers off;
 * plugins turn that off while they run, which also tells the button
 * driver that a plugin runs. */
void button_set_power_hold(bool enable);
#ifdef HAVE_GAME_KEYS
/* While a game runs the Menu key is BUTTON_PAD_A and Back BUTTON_PAD_B. The
 * centre held is BUTTON_PAD_MENU; let go sooner, it is a short press of
 * BUTTON_SELECT. */
void button_set_game_keys(bool enable);
#endif
#ifdef TARGET_POWEROFF_UNPROVEN
/* Whether that hold sent the last SYS_POWEROFF; clears it */
bool button_power_hold_taken(void);
#endif
#if !defined(YP3_VARIANT_T28M) \
    && (!defined(SL6801_CHIP) || SL6801_CHIP != 6806)
/* Games built for this keypad open their menu with Select+Up, a chord the
 * YP3-V can't press (Up, the centre and its volume keys share one ladder):
 * while a plugin runs there, Vol+ reports as that chord. */
static inline int yp3_plugin_keys(int btn)
{
    return (btn & BUTTON_VOL_UP) ?
           (btn & ~BUTTON_VOL_UP) | BUTTON_SELECT | BUTTON_UP : btn;
}
#endif

#if defined(M7_SL6806) && defined(YP3_DEV)
/* The touch chip's last channel bitmap (touchkeys-m7.c), for `keylog` */
uint8_t m7_touchkeys_raw(void);
#endif

#endif
