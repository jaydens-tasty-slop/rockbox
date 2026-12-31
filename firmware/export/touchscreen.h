/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2008 by Maurus Cuelenaere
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

#ifndef __TOUCHSCREEN_INCLUDE_H_
#define __TOUCHSCREEN_INCLUDE_H_

struct touchscreen_calibration
{
    int x[3][2];
    int y[3][2];
};

struct touchscreen_parameter
{
    int A, B, C, D, E, F;
    int divider;
};

enum touchscreen_mode
{
    TOUCHSCREEN_POINT = 0, /* touchscreen returns pixel co-ords */
    TOUCHSCREEN_BUTTON,    /* touchscreen returns BUTTON_* area codes
                              actual pixel value will still be accessible
                              from button_get_data */
};

enum touchevent_type
{
    TOUCHEVENT_NONE = 0,
    TOUCHEVENT_PRESS,
    TOUCHEVENT_CONTACT,
    TOUCHEVENT_RELEASE,
};

struct touchevent
{
    int type;
    short x, y;
    long tick;
};

extern struct touchscreen_parameter calibration_parameters;
extern const struct touchscreen_parameter default_calibration_parameters;
int touchscreen_calibrate(struct touchscreen_calibration *cal);
int touchscreen_to_pixels(int x, int y, int *data);
void touchscreen_set_mode(enum touchscreen_mode mode);
/* touchscreen_set_mode() for a list a plugin puts up */
void touchscreen_set_list_mode(enum touchscreen_mode mode);
enum touchscreen_mode touchscreen_get_mode(void);
void touchscreen_disable_mapping(void);
void touchscreen_reset_mapping(void);
int touchscreen_get_scroll_threshold(void);
void touchscreen_enable(bool en);
#ifndef HAS_BUTTON_HOLD
void touchscreen_enable_device(bool en);
bool touchscreen_is_enabled(void);
#endif

void touchscreen_last_state(int *x, int *y, int *state);

#ifdef TOUCHSCREEN_POINTS
/* The fingers on the glass now, TOUCHSCREEN_POINTS at most (as many as the
 * part tracks; button_read_device() still reports the first alone): up to
 * MAX into PTS, and their number. In screen pixels, mapped as
 * touchscreen_to_pixels() maps POINT mode's one, each with the part's id
 * for its finger (the same while that finger stays down). Safe from the
 * button tick: the target driver's last report, no bus access. */
struct touch_point { short x, y; unsigned char id; };
int touchscreen_read_points(struct touch_point *pts, int max);
/* The target driver's: the same, raw (as it passes the first to
 * touchscreen_to_pixels()) */
int touchscreen_read_points_device(struct touch_point *pts, int max);
#endif

#ifdef TOUCHSCREEN_FINGER_OFFSET
/* Where a finger aimed, from the Y its contact reported: the contact's
 * centre sits about TOUCHSCREEN_FINGER_OFFSET px below the aim. For a
 * target driver's real touches (not a script's), before the mapping */
int touchscreen_finger_y(int y);
#endif

#ifdef HAVE_TOUCH_FLING
/* A flick's velocity from the touch's timed reports, not from the button
 * events, which reach the UI late and in clumps. The target driver passes
 * each report while touched (raw, as for touchscreen_to_pixels()) at USEC,
 * lcd_usec() time; FIRST starts a touch. touchscreen_fling(): the velocity
 * at the newest report, in pixels a second, from a curve fitted to the last
 * 100 ms of them (Android's estimate), and 0 if the newest is over 80 ms
 * before NOW (a touch held still that the part stopped reporting). */
void touchscreen_track(int x, int y, unsigned long usec, bool first);
void touchscreen_fling(unsigned long now, int *xv, int *yv);
/* The touch let go at USEC (the target driver, when it sees the release):
 * touchscreen_fling() then gives the velocity at the release, whenever the
 * UI asks, not one gone stale while the UI was busy (a skin loading) */
void touchscreen_track_end(unsigned long usec);
/* The newest report: where (pixels) and when; false before any touch.
 * After a release, where it let go (the button status holds no point). */
bool touchscreen_last(int *x, int *y, unsigned long *usec);
#endif

#endif /* __TOUCHSCREEN_INCLUDE_H_ */
