/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player, by touch: point mode, controls drawn with the bars, edge
 * swipes.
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
#include "player.h"
#include "lib/touch_edges.h"

/* What the touch driver was set to before */
static enum touchscreen_mode touch_saved;

static struct {
    struct touch_edges e;       /* its gestures, and where it last was */
    enum osd_ctl ctl;           /* the control it went down on */
    enum { TM_PRESS, TM_SEEK, TM_SCRUB, TM_SCROLL, TM_EDGE, TM_NONE } mode;
    enum key hold_key;          /* its hold's key, once it has one */
    uint32_t base_ms;           /* a seek drag's start */
    int base;                   /* a drag's start along its way (canvas px) */
    int base_first;             /* a card's first row then */
} touch;

void touch_reset(void)
{
    touch_edges_reset(&touch.e);
    touch.hold_key = K_NONE;
    osd_press(OSD_CTL_NONE);
}

void touch_mode(bool point)
{
    if (point)
        touch_saved = rb->touchscreen_get_mode();
    rb->touchscreen_set_mode(point ? TOUCHSCREEN_POINT : touch_saved);
    touch_reset();
}

/* A finger's event (button: BUTTON_TOUCHSCREEN, a point or its release)
 * to the gesture it makes; *pressed: the finger has just gone down */
static bool touch_feed(long button, struct gesture_event *gesture,
                       bool *pressed)
{
    bool is_gesture = touch_edges_feed(&touch.e, button, gesture, pressed);

    if (*pressed)
    {
        touch.mode = TM_PRESS;
        touch.hold_key = K_NONE;
    }
    return is_gesture;
}

#ifdef HAVE_TOUCH_GESTURES
/* A drag has begun: is it Home's or Back's, as the core takes them? */
static bool touch_edge_start(const struct gesture_event *gesture)
{
    if (touch_edges_drag_start(&touch.e, gesture) == TOUCH_EDGE_NONE)
        return false;
    touch.mode = TM_EDGE;
    return true;
}

/* The finger is up after a drag: K_HOME or K_QUIT if it was an edge's, else
 * K_NONE */
static enum key touch_edge_end(const struct gesture_event *gesture)
{
    switch (touch_edges_release(&touch.e, gesture))
    {
    case TOUCH_EDGE_HOME:   return K_HOME;
    case TOUCH_EDGE_BACK:   return K_QUIT;
    default:                return K_NONE;
    }
}
#endif

/* A drag has just begun on the picture: what it is */
static void touch_drag_start(const struct gesture_event *gesture)
{
    int from_x, from_y, now_x, now_y;       /* as the picture is held */

    osd_press(OSD_CTL_NONE);
    osd_to_canvas(gesture->ox, gesture->oy, &from_x, &from_y);
    osd_to_canvas(gesture->x, gesture->y, &now_x, &now_y);
    touch.mode = TM_NONE;
#ifdef HAVE_TOUCH_GESTURES
    if (touch_edge_start(gesture))
        return;
#endif
    if (!movie.duration || abs(now_x - from_x) <= abs(now_y - from_y))
        return;
    if (touch.ctl == OSD_CTL_TIMELINE)
        touch.mode = TM_SCRUB;
    else if (touch.ctl == OSD_CTL_NONE)
    {
#ifdef HAVE_TOUCH_GESTURES
        /* a seek is not an edge's */
        const int zone = rb->transition_edge_zone();
        if (gesture->oy < zone || gesture->oy >= LCD_HEIGHT - zone ||
            gesture->ox < rb->transition_back_zone())
            return;
#endif
        touch.mode = TM_SEEK;
        touch.base = from_x;
        touch.base_ms = playback.seeking ? playback.seek_ms : playback.pos;
    }
}

/* The time under a finger on the timeline */
static uint32_t timeline_ms(const struct gesture_event *gesture)
{
    return (uint64_t)movie.duration *
           osd_timeline_at(gesture->x, gesture->y) / 1000;
}

/* A drag goes on, along the timeline or over the picture: aim the seek. The
 * picture's width is an eighth of the video, but one to ten minutes. */
static void touch_drag_seek(const struct gesture_event *gesture)
{
    uint32_t ms;

    if (touch.mode == TM_SCRUB)
        ms = timeline_ms(gesture);
    else
    {
        const uint32_t span = MIN(MAX(movie.duration / 8, 60000), 600000);
        int now_x, now_y;
        osd_to_canvas(gesture->x, gesture->y, &now_x, &now_y);
        ms = clamp_ms((int64_t)touch.base_ms +
                      (int64_t)(now_x - touch.base) * span / video_canvas()->w);
    }
    seek_to(ms);
    /* held until the finger lifts */
    playback.seek_tick = *rb->current_tick + HZ * 60;
}

/* A finger has gone down: light the control under it */
static void touch_down(void)
{
    touch.ctl = osd_hit(touch.e.x, touch.e.y);
    if (touch.ctl != OSD_CTL_NONE && touch.ctl != OSD_CTL_TIMELINE)
    {
        osd_press(touch.ctl);
        refresh_if_paused();
    }
}

static struct key_press touch_tap(const struct gesture_event *gesture)
{
    switch (touch.ctl)
    {
    case OSD_CTL_BACK:      return (struct key_press){ K_BACK, EV_PRESS };
    case OSD_CTL_MENU:      return (struct key_press){ K_MENU, EV_PRESS };
    case OSD_CTL_CAPTIONS:  return (struct key_press){ K_CAPTIONS, EV_PRESS };
    case OSD_CTL_PLAY:      return (struct key_press){ K_SELECT, EV_TAP };
    case OSD_CTL_REW:       return (struct key_press){ K_LEFT, EV_TAP };
    case OSD_CTL_FWD:       return (struct key_press){ K_RIGHT, EV_TAP };
    case OSD_CTL_TIMELINE:
        if (movie.duration)
            seek_to(timeline_ms(gesture));
        return (struct key_press){ K_NONE, EV_NONE };
    default:                return (struct key_press){ K_BARS, EV_PRESS };
    }
}

/* A held skip button starts to scan */
static struct key_press touch_hold(void)
{
    if (touch.mode == TM_PRESS && !touch.hold_key)
    {
        if (touch.ctl == OSD_CTL_REW)
            touch.hold_key = K_LEFT;
        else if (touch.ctl == OSD_CTL_FWD)
            touch.hold_key = K_RIGHT;
        if (touch.hold_key)
            return (struct key_press){ touch.hold_key, EV_HOLD };
    }
    return (struct key_press){ K_NONE, EV_NONE };
}

/* The finger is up after a hold or a drag */
static struct key_press touch_release(const struct gesture_event *gesture)
{
    enum key key = touch.hold_key;

    if (key)
    {
        touch.hold_key = K_NONE;
        return (struct key_press){ key, EV_RELEASE };
    }
    if (touch.mode == TM_SEEK || touch.mode == TM_SCRUB)
        playback.seek_tick = *rb->current_tick - SEEK_DELAY - 1;    /* now */
#ifdef HAVE_TOUCH_GESTURES
    else
        key = touch_edge_end(gesture);
#else
    (void)gesture;
#endif
    return (struct key_press){ key, key ? EV_PRESS : EV_NONE };
}

struct key_press touch_event(long button)
{
    struct gesture_event gesture;
    bool pressed;

    if (!touch_feed(button, &gesture, &pressed))
        return (struct key_press){ K_NONE, EV_NONE };
    if (pressed)
        touch_down();

    switch (gesture.id)
    {
    case GESTURE_LONG_PRESS:
        return touch_hold();
    case GESTURE_DRAGSTART:
        if (touch.mode == TM_PRESS && !touch.hold_key)
            touch_drag_start(&gesture);
        /* fall through */
    case GESTURE_DRAG:
        if (touch.mode == TM_SEEK || touch.mode == TM_SCRUB)
            touch_drag_seek(&gesture);
        break;
    case GESTURE_TAP:
        touch_edges_up(&touch.e);
        osd_press(OSD_CTL_NONE);
        return touch_tap(&gesture);
    case GESTURE_RELEASE:
        touch_edges_up(&touch.e);
        osd_press(OSD_CTL_NONE);
        return touch_release(&gesture);
    }
    return (struct key_press){ K_NONE, EV_NONE };
}

enum card_touch card_touch(long button, int *row, bool *left)
{
    struct gesture_event gesture;
    bool pressed;
    int x, y;       /* as the picture is held */

    if (!touch_feed(button, &gesture, &pressed))
        return CT_NONE;
    switch (gesture.id)
    {
    case GESTURE_DRAGSTART:
        if (touch.mode != TM_PRESS)
            break;
        touch.mode = TM_NONE;
#ifdef HAVE_TOUCH_GESTURES
        if (touch_edge_start(&gesture))
            break;
#endif
        touch.mode = TM_SCROLL;
        osd_to_canvas(gesture.ox, gesture.oy, &x, &touch.base);
        touch.base_first = osd_card_first();
        /* fall through */
    case GESTURE_DRAG:
        if (touch.mode == TM_SCROLL)
        {
            osd_to_canvas(gesture.x, gesture.y, &x, &y);
            osd_card_scroll(touch.base_first -
                            (y - touch.base) / osd_card_row_h());
        }
        break;
    case GESTURE_TAP:
        touch_edges_up(&touch.e);
        *row = osd_card_hit(gesture.x, gesture.y, left);
        return *row == OSD_CARD_OUTSIDE ? CT_CLOSE : CT_ROW;
    case GESTURE_RELEASE:
        touch_edges_up(&touch.e);
#ifdef HAVE_TOUCH_GESTURES
        if (touch.mode == TM_EDGE)
        {
            const enum key key = touch_edge_end(&gesture);
            return key == K_HOME ? CT_HOME : key == K_QUIT ? CT_CLOSE : CT_NONE;
        }
#endif
        break;
    }
    return CT_NONE;
}
