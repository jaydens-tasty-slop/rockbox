/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * TS28 keys and touchscreen. Names and places from the user's intake notes
 * (2026-11-16); each key's hardware (pin, ADC level) from L-F-0031, the
 * levels measured. The "skip / volume" keys carry one label for both jobs; which
 * job a short press does is the keymap's choice (keymap-ts28.c).
 */
#ifndef __BUTTON_TARGET_H__
#define __BUTTON_TARGET_H__

#include <stdbool.h>

/* Keys */
#define BUTTON_POWER        0x00000001 /* bottom edge */
#define BUTTON_BACK         0x00000002 /* left side, top */
#define BUTTON_PLAY         0x00000004 /* left side, middle: play/pause */
#define BUTTON_MENU         0x00000008 /* left side, bottom: "M" */
#define BUTTON_VOL_UP       0x00000010 /* right side, top: skip right / volume up */
#define BUTTON_VOL_DOWN     0x00000020 /* right side, bottom: skip left / volume down */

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

#define BUTTON_MAIN (BUTTON_POWER | BUTTON_BACK | BUTTON_PLAY | BUTTON_MENU | \
                     BUTTON_VOL_UP | BUTTON_VOL_DOWN)

/* The on-screen pad's buttons (button.h). Keys and the grid use bits 0-14 and
 * the modifiers 25-29, so A..VIEW take the ten free bits 15-24 and Home the
 * last free one, 30; there are no spare bits left for the directions, which
 * are the grid cells that pluginlib's touch table already reads as them. */
#define BUTTON_PAD_SHIFT    15
#define BUTTON_PAD_HOME     0x40000000
#define BUTTON_PAD_UP       BUTTON_TOPMIDDLE
#define BUTTON_PAD_DOWN     BUTTON_BOTTOMMIDDLE
#define BUTTON_PAD_LEFT     BUTTON_MIDLEFT
#define BUTTON_PAD_RIGHT    BUTTON_MIDRIGHT

#define POWEROFF_BUTTON BUTTON_POWER
#define POWEROFF_COUNT  30

#endif /* __BUTTON_TARGET_H__ */
