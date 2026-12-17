/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
*
* This program is free software; you can redistribute it and/or
* modify it under the terms of the GNU General Public License
* as published by the Free Software Foundation; either version 2
* of the License, or (at your option) any later version.
*
* This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
* KIND, either express or implied.
*
****************************************************************************/

#include "plugin.h"
#include "touch_edges.h"

#ifdef HAVE_TOUCHSCREEN

void touch_edges_reset(struct touch_edges *te)
{
    rb->gesture_reset(&te->g);
    te->down = false;
    te->edge = TOUCH_EDGE_NONE;
}

void touch_edges_up(struct touch_edges *te)
{
    te->down = false;
}

bool touch_edges_feed(struct touch_edges *te, long button,
                      struct gesture_event *g, bool *press)
{
    struct touchevent ev;
    intptr_t data = rb->button_get_data();

    *press = false;
    if (button & BUTTON_REL)
    {
        if (!te->down)
            return false;
        te->down = false;       /* up, whatever gesture the finger made */
        ev.type = TOUCHEVENT_RELEASE;
        ev.x = te->x;
        ev.y = te->y;
    }
    else
    {
        ev.type = te->down ? TOUCHEVENT_CONTACT : TOUCHEVENT_PRESS;
        ev.x = (data >> 16) & 0xffff;
        ev.y = data & 0xffff;
    }
    ev.tick = *rb->current_tick;
    *press = ev.type == TOUCHEVENT_PRESS;
    if (*press)
    {
        rb->gesture_vel_reset(&te->v);
        te->down = true;
        te->edge = TOUCH_EDGE_NONE;
    }
    te->x = ev.x;
    te->y = ev.y;
    rb->gesture_process(&te->g, &ev);
    rb->gesture_vel_process(&te->v, &ev);
    if (!rb->gesture_get_event_in_vp(&te->g, g, NULL))
        return false;
    /* lifted straight after a long press, before any hold: the core leaves
     * it a long press, and a caller waiting for the release never sees one */
    if (ev.type == TOUCHEVENT_RELEASE && g->id == GESTURE_LONG_PRESS)
        g->id = GESTURE_RELEASE;
    return true;
}

#ifdef HAVE_TOUCH_GESTURES
enum touch_edge touch_edges_drag_start(struct touch_edges *te,
                                       const struct gesture_event *g)
{
    const bool bottom = g->oy >= LCD_HEIGHT - rb->transition_edge_zone();

    te->edge = TOUCH_EDGE_NONE;
    if (abs(g->y - g->oy) > abs(g->x - g->ox) && bottom && g->y < g->oy &&
        rb->transition_arrived_moving(g))
        te->edge = TOUCH_EDGE_HOME;
    else if (g->ox < rb->transition_back_zone() && !bottom &&
             g->x - g->ox > abs(g->y - g->oy))
        te->edge = TOUCH_EDGE_BACK;
    return te->edge;
}

enum touch_edge touch_edges_release(struct touch_edges *te,
                                    const struct gesture_event *g)
{
    int xv, yv;

    rb->gesture_vel_get(&te->v, &xv, &yv);
    if (te->edge == TOUCH_EDGE_HOME &&
        rb->transition_swipe_taken(g->oy - g->y, -yv))
        return TOUCH_EDGE_HOME;
    if (te->edge == TOUCH_EDGE_BACK &&
        rb->transition_swipe_taken(g->x - g->ox, xv))
        return TOUCH_EDGE_BACK;
    return TOUCH_EDGE_NONE;
}
#endif /* HAVE_TOUCH_GESTURES */

#endif /* HAVE_TOUCHSCREEN */
