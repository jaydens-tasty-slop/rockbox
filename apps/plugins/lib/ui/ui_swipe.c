/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_screen.h"

#ifdef HAVE_TOUCHSCREEN

#define PAGE_DISTANCE   (LCD_WIDTH / 6)
#define FLICK_DISTANCE  (LCD_WIDTH / 12)    /* more than a finger slips */
#define FLICK_SPEED     200                 /* px a second */

int ui_swipe(const struct ui_event *event)
{
    int across = event->x - event->start_x, down = event->y - event->start_y;
    int distance = abs(across);
    int speed = across < 0 ? -event->velocity_x : event->velocity_x;
    bool is_flick = speed >= FLICK_SPEED && distance >= FLICK_DISTANCE;
    bool goes_back = speed <= -FLICK_SPEED;

    if (event->type != UI_TOUCH_UP || event->from_edge ||
        distance <= abs(down))
        return 0;
    if (!is_flick && (distance < PAGE_DISTANCE || goes_back))
        return 0;
    return across < 0 ? 1 : -1;
}

#endif /* HAVE_TOUCHSCREEN */
