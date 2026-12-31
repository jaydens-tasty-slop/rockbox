/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The backlight, which is the lamp. While it is lit it stays on whatever the
 * user's settings say; they come back when the app leaves. */
#ifndef AMBIENT_BRIGHTNESS_H
#define AMBIENT_BRIGHTNESS_H

#include "plugin.h"

#define DARKEST_PERCENT 2

/* What one press of a key changes: enough for the next step of the panel's
 * backlight */
#if defined(HAVE_BACKLIGHT_BRIGHTNESS) && \
    MAX_BRIGHTNESS_SETTING - MIN_BRIGHTNESS_SETTING < 16
#define BRIGHTNESS_STEP 10
#else
#define BRIGHTNESS_STEP 5
#endif

/* Below a part of the way the backlight can go no lower, and the picture
 * itself gets darker: brightness_of_picture() */
void brightness_set(int percent);
int brightness_of_picture(int percent);         /* 0..100 */

/* Off until brightness_set() */
void brightness_off(void);
void brightness_give_back(void);

#endif
