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

#ifndef _PLUGIN_LIB_TOUCH_EDGES_H_
#define _PLUGIN_LIB_TOUCH_EDGES_H_

#include "plugin.h"

#ifdef HAVE_TOUCHSCREEN

/* A finger's raw touch events (BUTTON_TOUCHSCREEN in point mode) to
 * gestures, and with touch gestures the core's Home and Back swipes: Home
 * is up from the bottom strip, Back right from the left strip. */

enum touch_edge
{
    TOUCH_EDGE_NONE,
    TOUCH_EDGE_HOME,
    TOUCH_EDGE_BACK,
};

struct touch_edges
{
    struct gesture g;
    struct gesture_vel v;
    bool down;                  /* a finger is on the glass */
    short x, y;                 /* where it last was */
    enum touch_edge edge;       /* the edge swipe the drag is, if any */
    long gtick;                 /* the gesture's clock (touch_edges_feed) */
    long read_tick;             /* when the last event was read */
    bool more_waited;           /* and others waited behind it */
};

/* Forget a finger's state */
void touch_edges_reset(struct touch_edges *te);

/* The finger is up (a tap has been taken): ignore its release */
void touch_edges_up(struct touch_edges *te);

/* A touch event (button: BUTTON_TOUCHSCREEN, a point or its release) to
 * the gesture it makes. *press is set if the finger has just gone down. */
bool touch_edges_feed(struct touch_edges *te, long button,
                      struct gesture_event *g, bool *press);

#ifdef HAVE_TOUCH_GESTURES
/* A drag has begun (GESTURE_DRAGSTART): is it Home's or Back's? Returns the
 * edge, TOUCH_EDGE_NONE for a drag of the plugin's own. */
enum touch_edge touch_edges_drag_start(struct touch_edges *te,
                                       const struct gesture_event *g);

/* The finger is up after a drag (GESTURE_RELEASE): the edge that was taken
 * (far or fast enough), TOUCH_EDGE_NONE if none. */
enum touch_edge touch_edges_release(struct touch_edges *te,
                                    const struct gesture_event *g);
#endif

#endif /* HAVE_TOUCHSCREEN */
#endif /* _PLUGIN_LIB_TOUCH_EDGES_H_ */
