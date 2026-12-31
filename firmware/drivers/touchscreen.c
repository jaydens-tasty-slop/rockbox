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

#include "config.h"
#include "button.h"
#include "button-target.h"
#include "touchscreen.h"
#include "string.h"
#include "logf.h"
#include "lcd.h"
#if defined(HAVE_TOUCH_FLING) || defined(TOUCHSCREEN_FINGER_OFFSET)
#include <stdlib.h>
#include "system.h"
#endif
#if CONFIG_KEYPAD == TS28_PAD
#include "kernel.h"
#endif

/* Size of the 'dead zone' around each 3x3 button */
#define BUTTON_MARGIN_X (int)(LCD_WIDTH * 0.03)
#define BUTTON_MARGIN_Y (int)(LCD_HEIGHT * 0.03)

static bool touch_enabled = true;
static enum touchscreen_mode current_mode = TOUCHSCREEN_POINT;
static const int touchscreen_buttons[3][3] =
{
    {BUTTON_TOPLEFT,    BUTTON_TOPMIDDLE,    BUTTON_TOPRIGHT},
    {BUTTON_MIDLEFT,    BUTTON_CENTER,       BUTTON_MIDRIGHT},
    {BUTTON_BOTTOMLEFT, BUTTON_BOTTOMMIDDLE, BUTTON_BOTTOMRIGHT}
};

#ifndef DEFAULT_TOUCHSCREEN_CALIBRATION
#define DEFAULT_TOUCHSCREEN_CALIBRATION { .A=1, .B=0, .C=0, \
                                          .D=0, .E=1, .F=0, \
                                          .divider=1 }
#endif

struct touchscreen_parameter calibration_parameters
                                              = DEFAULT_TOUCHSCREEN_CALIBRATION;
const struct touchscreen_parameter default_calibration_parameters
                                              = DEFAULT_TOUCHSCREEN_CALIBRATION;

void touchscreen_disable_mapping(void)
{
#define C(x) calibration_parameters.x
    C(A) = C(E) = 1;
    C(B) = C(C) = C(D) = C(F) = 0;
    C(divider) = 1;
#undef C
}

void touchscreen_reset_mapping(void)
{
    memcpy(&calibration_parameters, &default_calibration_parameters,
           sizeof(struct touchscreen_parameter));
}

int touchscreen_calibrate(struct touchscreen_calibration *cal)
{
#define C(x)   calibration_parameters.x /* Calibration */
#define S(i,j) cal->i[j][0]             /* Screen */
#define D(i,j) cal->i[j][1]             /* Display */
    long divider = (S(x,0) - S(x,2)) * (S(y,1) - S(y,2)) -
                   (S(x,1) - S(x,2)) * (S(y,0) - S(y,2));

    if(divider == 0)
        return -1;
    else
        C(divider) = divider;

    C(A) = (D(x,0) - D(x,2)) * (S(y,1) - S(y,2)) -
           (D(x,1) - D(x,2)) * (S(y,0) - S(y,2));

    C(B) = (S(x,0) - S(x,2)) * (D(x,1) - D(x,2)) -
           (D(x,0) - D(x,2)) * (S(x,1) - S(x,2));

    C(C) = S(y,0) * (S(x,2) * D(x,1) - S(x,1) * D(x,2)) +
           S(y,1) * (S(x,0) * D(x,2) - S(x,2) * D(x,0)) +
           S(y,2) * (S(x,1) * D(x,0) - S(x,0) * D(x,1));

    C(D) = (D(y,0) - D(y,2)) * (S(y,1) - S(y,2)) -
           (D(y,1) - D(y,2)) * (S(y,0) - S(y,2));

    C(E) = (S(x,0) - S(x,2)) * (D(y,1) - D(y,2)) -
           (D(y,0) - D(y,2)) * (S(x,1) - S(x,2));

    C(F) = S(y,0) * (S(x,2) * D(y,1) - S(x,1) * D(y,2)) +
           S(y,1) * (S(x,0) * D(y,2) - S(x,2) * D(y,0)) +
           S(y,2) * (S(x,1) * D(y,0) - S(x,0) * D(y,1));

    logf("A: %lX B: %lX C: %lX", C(A), C(B), C(C));
    logf("D: %lX E: %lX F: %lX", C(D), C(E), C(F));
    logf("divider: %lX", C(divider));

    return 0;
#undef C
#undef S
#undef D
}

static void map_pixels(int *x, int *y)
{
#define C(x) calibration_parameters.x
    int _x = *x, _y = *y;

    *x = (C(A) * _x + C(B) * _y + C(C)) / C(divider);
    *y = (C(D) * _x + C(E) * _y + C(F)) / C(divider);
#undef C
}

#ifdef TOUCHSCREEN_FINGER_OFFSET
/* A fingertip's contact lands below the point its owner aims at, the
 * keyboards' well-known offset (docs: 0.7-1.5 mm on phones, outward at the
 * sides too). The full shift from about a third of the way down; none at
 * the top, where aim and contact agree, rising over the next tenths; and
 * tapering to none over the bottom 2x the shift, so that the last rows and
 * the edge, where Home's swipe starts, stay reachable. Monotonic. */
int touchscreen_finger_y(int y)
{
    const int full = TOUCHSCREEN_FINGER_OFFSET;
    const int top = LCD_HEIGHT / 10, ramp = LCD_HEIGHT * 4 / 10;
    const int bottom = LCD_HEIGHT - 1 - 2 * full;
    int shift;
    if (y <= top)
        shift = 0;
    else if (y < ramp)
        shift = full * (y - top) / (ramp - top);
    else if (y <= bottom)
        shift = full;
    else
        shift = MAX(0, full * (LCD_HEIGHT - 1 - y) / (LCD_HEIGHT - 1 - bottom));
    return y - shift;
}
#endif

#ifdef TOUCHSCREEN_POINTS
int touchscreen_read_points(struct touch_point *pts, int max)
{
    if (!touch_enabled)
        return 0;
#ifdef HAVE_WAKING_TOUCH
    if (button_touch_only_wakes())
        return 0;
#endif
    const int n = touchscreen_read_points_device(pts, MIN(max, TOUCHSCREEN_POINTS));
    for (int i = 0; i < n; i++) {
        int x = pts[i].x, y = pts[i].y;
        map_pixels(&x, &y);
        pts[i].x = x;
        pts[i].y = y;
    }
    return n;
}
#endif

/* TODO: add jitter (and others) filter */
int touchscreen_to_pixels(int x, int y, int *data)
{
    if(!touch_enabled)
        return 0;
    x &= 0xFFFF;
    y &= 0xFFFF;

    map_pixels(&x, &y);

    if (current_mode == TOUCHSCREEN_BUTTON)
    {
        int column = 0, row = 0;

        if (x < LCD_WIDTH/3 - BUTTON_MARGIN_X)
           column = 0;
        else if (x > LCD_WIDTH/3 + BUTTON_MARGIN_X &&
                 x < 2*LCD_WIDTH/3 - BUTTON_MARGIN_X)
           column = 1;
        else if (x > 2*LCD_WIDTH/3 + BUTTON_MARGIN_X)
           column = 2;
        else
           return BUTTON_NONE;

        if (y < LCD_HEIGHT/3 - BUTTON_MARGIN_Y)
           row = 0;
        else if (y > LCD_HEIGHT/3 + BUTTON_MARGIN_Y &&
                 y < 2*LCD_HEIGHT/3 - BUTTON_MARGIN_Y)
           row = 1;
        else if (y > 2*LCD_HEIGHT/3 + BUTTON_MARGIN_Y)
           row = 2;
        else
            return BUTTON_NONE;
        
        return touchscreen_buttons[row][column];
    }
    else
    {
        *data = (x << 16 | y);
        return BUTTON_TOUCHSCREEN;
    }
}

#ifdef HAVE_TOUCH_FLING
/* Android's velocity estimate, its VelocityTracker's default (LSQ2): the
 * reports of the last 100 ms, none from before a pause over 40 ms, fitted
 * by least squares to position = b0 + b1 t + b2 t^2, and the slope b1 at
 * the newest; two reports give a line. Its 40 ms for the release is 80
 * here, as in Chromium's port of it, for a release that comes late (here:
 * the button tick and the UI thread's queue). From the behaviour and
 * constants of AOSP's VelocityTracker (Apache-2.0) and Chromium's
 * ui/events/velocity_tracker (BSD-3-Clause), described in the port's
 * notes; the code is this port's own. */
#define TRACK_SAMPLES   12      /* ~145 ms of reports at the TS28's ~82 a second */
#define TRACK_WINDOW    100000  /* us: the fit is over the reports this recent */
#ifdef TOUCH_TRACK_GAP
#define TRACK_GAP       TOUCH_TRACK_GAP
#else
#define TRACK_GAP       40000   /* us: a pause this long ends the motion before it */
#endif
#define TRACK_STALE     80000   /* us: an older newest report means a still touch */
#define TRACK_RECENT    30000   /* us: whether the touch goes back shows in these */

static struct { short x, y; unsigned long t; } track[TRACK_SAMPLES];
static int track_next, track_count;
static bool track_ended;            /* let go, at track_end_t */
static unsigned long track_end_t;

void touchscreen_track(int x, int y, unsigned long usec, bool first)
{
    x &= 0xffff;
    y &= 0xffff;
    map_pixels(&x, &y);
    if (first) {
        track_count = 0;
        track_ended = false;
    }
    track[track_next].x = x;
    track[track_next].y = y;
    track[track_next].t = usec;
    track_next = (track_next + 1) % TRACK_SAMPLES;
    if (track_count < TRACK_SAMPLES)
        track_count++;
}

/* NUM / DEN * SCALE without overflow: both shrink first (to 51 bits) */
static int scaled_ratio(int64_t num, int64_t den, int scale)
{
    while (num > (1LL << 51) || num < -(1LL << 51) || den > (1LL << 51) ||
           den < -(1LL << 51)) {
        num /= 2;
        den /= 2;
    }
    return den ? num * scale / den : 0;
}

bool touchscreen_last(int *x, int *y, unsigned long *usec)
{
    int oldlevel = disable_irq_save();
    const int n = track_count, k = (track_next + TRACK_SAMPLES - 1) % TRACK_SAMPLES;
    *x = track[k].x;
    *y = track[k].y;
    *usec = track[k].t;
    restore_irq(oldlevel);
    return n > 0;
}

void touchscreen_track_end(unsigned long usec)
{
    track_end_t = usec;
    track_ended = true;
}

/* A stroke that stops makes the curve overshoot: at a touch that rests, or
 * rolls back a pixel as it lifts, its slope was as much as 1000 px/s against
 * the stroke, and a swipe counted as on its way back. So V against the way
 * from FROM counts only as far as the last US bear it out, which began at
 * RECENT (both seen from the newest report). */
static int without_overshoot(int v, int from, int recent, long us)
{
    if (from == 0 || v == 0 || (v > 0) != (from > 0))
        return v;
    const int back = -recent * (1000000 / us);
    if (v > 0)
        return MAX(0, MIN(v, back));
    return MIN(0, MAX(v, back));
}

#ifdef TOUCH_TRACK_SHORT
/* Of a curve's slope and a line's: the line's, but for a curve that goes the
 * same way and faster */
static int faster(int curve, int line)
{
    return (curve ^ line) >= 0 && abs(curve) > abs(line) ? curve : line;
}
#endif

void touchscreen_fling(unsigned long now, int *xv, int *yv)
{
    typeof(track) s;
    int oldlevel = disable_irq_save();  /* a key script's touches come from the tick */
    int n = track_count, newest = track_next + TRACK_SAMPLES - 1;
    memcpy(s, track, sizeof s);
    if (track_ended && (long)(now - track_end_t) > 0)
        now = track_end_t;              /* let go: the velocity at the release */
    restore_irq(oldlevel);

    *xv = *yv = 0;
    if (n < 2)
        return;
    const int k0 = newest % TRACK_SAMPLES;
    const unsigned long last = s[k0].t;
    if ((long)(now - last) > TRACK_STALE)
        return;
    /* sums over the reports, time u in half milliseconds back from the
     * newest (u <= 0), positions from the newest's: within 2^63 for 12 */
    int64_t c = 0, su = 0, suu = 0, su3 = 0, su4 = 0;
    int64_t sx = 0, sux = 0, suux = 0, sy = 0, suy = 0, suuy = 0;
    long before = 0, recent = 0;
    int from_x = 0, from_y = 0, recent_x = 0, recent_y = 0;
    for (int i = 0; i < n; i++) {
        const int k = (newest - i) % TRACK_SAMPLES;
        const long t = (long)(s[k].t - last);   /* <= 0 */
        if (-t > TRACK_WINDOW || before - t > TRACK_GAP)
            break;
        before = t;
        const int64_t u = t / 500, uu = u * u;
        const int x = s[k].x - s[k0].x, y = s[k].y - s[k0].y;
        from_x = x;
        from_y = y;
        if (!recent || -t <= TRACK_RECENT) {
            recent = -t;
            recent_x = x;
            recent_y = y;
        }
        c++;
        su += u; suu += uu; su3 += uu * u; su4 += uu * uu;
        sx += x; sux += u * x; suux += uu * x;
        sy += y; suy += u * y; suuy += uu * y;
    }
    if (c < 2)
        return;
    /* Cramer's rule for b1: the curve's determinant, else a line's */
    const int64_t det = c * (suu * su4 - su3 * su3) - su * (su * su4 - su3 * suu) +
                        suu * (su * su3 - suu * suu);
    if (c >= 3 && det) {
        *xv = scaled_ratio(c * (sux * su4 - su3 * suux) - sx * (su * su4 - su3 * suu) +
                           suu * (su * suux - sux * suu), det, 2000);
        *yv = scaled_ratio(c * (suy * su4 - su3 * suuy) - sy * (su * su4 - su3 * suu) +
                           suu * (su * suuy - suy * suu), det, 2000);
    } else {
        const int64_t d = c * suu - su * su;
        *xv = scaled_ratio(c * sux - su * sx, d, 2000);
        *yv = scaled_ratio(c * suy - su * sy, d, 2000);
    }
#ifdef TOUCH_TRACK_SHORT
    /* So few reports, unevenly apart, are a stroke too short to have come to
     * rest: a curve through them that says so is wrong */
    if (c >= 3 && c < TOUCH_TRACK_SHORT) {
        const int64_t d = c * suu - su * su;
        *xv = faster(*xv, scaled_ratio(c * sux - su * sx, d, 2000));
        *yv = faster(*yv, scaled_ratio(c * suy - su * sy, d, 2000));
    }
#endif
    if (recent) {
        *xv = without_overshoot(*xv, from_x, recent_x, recent);
        *yv = without_overshoot(*yv, from_y, recent_y, recent);
    }
}
#endif /* HAVE_TOUCH_FLING */

void touchscreen_set_mode(enum touchscreen_mode mode)
{
    current_mode = mode;
}

void touchscreen_set_list_mode(enum touchscreen_mode mode)
{
#if CONFIG_KEYPAD == TS28_PAD
    /* A list a press on a plugin's grid put up (its pause menu): read in
     * the list's mode, the rest of that touch is a tap where it lifts (on
     * the title: Back), and a quick tap shut the menu it opened. The list
     * starts after the lift, its events dropped. */
    if (current_mode == TOUCHSCREEN_BUTTON && mode != TOUCHSCREEN_BUTTON) {
        int grid = 0;
        for (int i = 0; i < 9; i++)
            grid |= touchscreen_buttons[i / 3][i % 3];
        if (button_status() & grid) {
            while (button_status() & grid)
                sleep(HZ / 50);
            button_clear_queue();
        }
    }
#endif
    current_mode = mode;
}

enum touchscreen_mode touchscreen_get_mode(void)
{
    return current_mode;
}

#ifndef HAS_BUTTON_HOLD
void touchscreen_enable(bool en)
{
    if(en != touch_enabled)
    {
        touch_enabled = en;
        touchscreen_enable_device(en);
    }
}

bool touchscreen_is_enabled(void)
{
    return touch_enabled;
}
#endif

#if ((CONFIG_PLATFORM & PLATFORM_ANDROID) == 0) || defined(DX50) || defined(DX90)
/* android has an API for this */

#define TOUCH_SLOP      16u
#define REFERENCE_DPI   160

int touchscreen_get_scroll_threshold(void)
{
#ifdef LCD_DPI
    const int dpi = LCD_DPI;
#else
    const int dpi = lcd_get_dpi();
#endif

    /* Inspired by Android calculation
     *
     * float density = real dpi / reference dpi (=160)
     * int threshold = (int) (density * TOUCH_SLOP + 0.5f);(original calculation)
     *
     * + 0.5f is for rounding, we use fixed point math to achieve that
     */

    int result = dpi * (TOUCH_SLOP<<1) / REFERENCE_DPI;
    result += result & 1; /* round up if needed */
    return result>>1;
}

#endif
