/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef YP3_BUTTON_TARGET_H
#define YP3_BUTTON_TARGET_H
#include <stdbool.h>
#define BUTTON_UP 0x01
#define BUTTON_DOWN 0x02
#define BUTTON_LEFT 0x04
#define BUTTON_RIGHT 0x08
#define BUTTON_SELECT 0x10
/* The volume keys and side Power key of the YP3-V and YP3-M800; no other board
 * has them (their PMU key is the centre, BUTTON_SELECT). The YP3-M800's Menu
 * and Back are BUTTON_PAD_* (touchkeys-yp3.c). */
#define BUTTON_VOL_UP 0x20
#define BUTTON_VOL_DOWN 0x40
#define BUTTON_POWER 0x80
#define BUTTON_MAIN 0xff
/* The PMU key (the centre, or the YP3-V's Power) held 3 s powers off;
 * plugins turn that off while they run, which also tells the button
 * driver that a plugin runs. */
void button_set_power_hold(bool enable);
/* Games built for this keypad open their menu with Select+Up, a chord the
 * YP3-V can't press (Up, the centre and its volume keys share one ladder):
 * while a plugin runs there, Vol+ reports as that chord. */
static inline int yp3_plugin_keys(int btn)
{
    return (btn & BUTTON_VOL_UP) ?
           (btn & ~BUTTON_VOL_UP) | BUTTON_SELECT | BUTTON_UP : btn;
}
#endif
