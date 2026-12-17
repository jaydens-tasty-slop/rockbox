/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TS17_BUTTON_TARGET_H
#define TS17_BUTTON_TARGET_H

/* The ring (M top, previous left, next right, back bottom) and centre use
 * the YP3's five buttons, so its keymaps and plugin layouts apply. */
#define BUTTON_UP       0x01
#define BUTTON_DOWN     0x02
#define BUTTON_LEFT     0x04
#define BUTTON_RIGHT    0x08
#define BUTTON_SELECT   0x10
#define BUTTON_VOL_UP   0x20
#define BUTTON_VOL_DOWN 0x40
#define BUTTON_POWER    0x80
#define BUTTON_MAIN     0xff

#define POWEROFF_BUTTON BUTTON_POWER
#define POWEROFF_COUNT  20          /* repeats: about 2 s held (button.c) */

#endif /* TS17_BUTTON_TARGET_H */
