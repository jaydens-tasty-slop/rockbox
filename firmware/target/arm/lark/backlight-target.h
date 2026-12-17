/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LARK_BACKLIGHT_TARGET_H
#define LARK_BACKLIGHT_TARGET_H

#include <stdbool.h>

bool backlight_hw_init(void);
void backlight_hw_on(void);
void backlight_hw_off(void);
void backlight_hw_brightness(int brightness);

/* The board's LCD driver: returns once a display-on has had time to show */
void lcd_wait_shown(void);

#endif /* LARK_BACKLIGHT_TARGET_H */
