/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "brightness.h"
#include "lib/helper.h"

/* From here up the backlight changes; below it is at its lowest */
#ifdef HAVE_BACKLIGHT_BRIGHTNESS
#define BACKLIGHT_FROM 20
#else
#define BACKLIGHT_FROM 100
#endif

enum { USERS_OWN, LIT, OFF };
static int mode = USERS_OWN;
static int level_set;

static int backlight_level(int percent)
{
#ifdef HAVE_BACKLIGHT_BRIGHTNESS
    int range = MAX_BRIGHTNESS_SETTING - MIN_BRIGHTNESS_SETTING;
    int above = MAX(percent - BACKLIGHT_FROM, 0);
    int all = 100 - BACKLIGHT_FROM;

    return MIN_BRIGHTNESS_SETTING + (above * range + all / 2) / all;
#else
    return percent > 0;
#endif
}

int brightness_of_picture(int percent)
{
    return MIN(percent * 100 / BACKLIGHT_FROM, 100);
}

void brightness_set(int percent)
{
    int level = backlight_level(percent);

    if (mode != LIT) {
        backlight_force_on();
        rb->backlight_on();
    }
    if (mode != LIT || level != level_set)
        backlight_brightness_set(level);
    mode = LIT;
    level_set = level;
}

void brightness_off(void)
{
    if (mode == OFF)
        return;
    rb->backlight_set_timeout(-1);
#if CONFIG_CHARGING
    rb->backlight_set_timeout_plugged(-1);
#endif
    rb->backlight_off();
    mode = OFF;
}

void brightness_give_back(void)
{
    if (mode == USERS_OWN)
        return;
    backlight_brightness_use_setting();
    backlight_use_settings();
    rb->backlight_on();
    mode = USERS_OWN;
}
