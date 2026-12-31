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
/* The on-screen pad's layout and its touch to buttons. The layout comes
 * from the panel's size in millimetres: thumb-sized controls whatever the
 * dpi. Every finger belongs, from where it lands until it lifts, to the
 * screen, the d-pad or the keys: a thumb that lands on the d-pad steers by
 * its angle to the centre wherever it rolls, and one that lands above the
 * pad stays the game's. */
#include "config.h"
#include <stdlib.h>
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "touchscreen.h"
#include "lcd.h"
#include "onscreen_pad.h"

#ifndef HAVE_PAD_BUTTONS
#error "the on-screen pad presses BUTTON_PAD_*"
#endif
#ifdef TOUCHSCREEN_POINTS
#define PAD_POINTS TOUCHSCREEN_POINTS
#else
/* A panel that reports one finger: the touch the button driver read, in
 * point mode (grid mode leaves no position) */
#define PAD_POINTS 1
struct touch_point { short x, y; unsigned char id; };
#endif

#ifndef LCD_DPI
#define LCD_DPI 160
#endif

/* everything the touch driver reports for a finger */
#define TOUCH_BITS (BUTTON_TOUCHSCREEN | BUTTON_TOPLEFT | BUTTON_TOPMIDDLE | \
                    BUTTON_TOPRIGHT | BUTTON_MIDLEFT | BUTTON_CENTER | \
                    BUTTON_MIDRIGHT | BUTTON_BOTTOMLEFT | BUTTON_BOTTOMMIDDLE | \
                    BUTTON_BOTTOMRIGHT)

static struct onscreen_pad_layout L;
static volatile bool enabled;
static volatile signed char request;    /* for the tick: 1 on, -1 off */
static bool tick_on;                /* the tick's own view of it */
static bool draining;               /* off, a finger from the pad still down */
static volatile unsigned held;
/* a press while others are held, reported alone at first (below) */
#define SOLO_TICKS 2
static unsigned solo, prev_bits;
static long solo_until;

#ifndef TOUCHSCREEN_POINTS
/* One finger, read through button_read_device(): it gives the point only
 * in TOUCHSCREEN_POINT mode, and plugins start in grid mode. While the pad
 * is on it holds point mode, set and given back by onscreen_pad_enable()
 * on the caller's thread, so the game has its mode again before the
 * plugin returns and plugin.c sets the user's. A mode the game sets
 * meanwhile is the one given back (the tick sees it). A grid-mode game
 * gets no canvas touches while the pad is on. After switch-off a pad
 * finger still down is known by any touch bit until it lifts: its owner
 * is fixed, its point not needed. */
static enum touchscreen_mode game_mode;
static volatile bool mode_held;
#endif

enum owner { OWN_NONE, OWN_SCREEN, OWN_DPAD, OWN_KEYS };
#define IDS 16                      /* touch ids, as the chip numbers them */
static unsigned char owner[IDS];

/* tenths of a millimetre to pixels */
static int mm(int t10)
{
    return (t10 * L.dpi + 127) / 254;
}

static void layout(int w, int h, int dpi)
{
    L.w = w;
    L.h = h;
    L.dpi = dpi;
    int m = mm(8);
    int D = mm(65);
    int dy = D * 35 / 100;
    int lab = mm(3);
    L.margin = m;
    L.cap = mm(14);
    L.d = D;
    /* the small keys, a thin row of their own above the rest: Select and
     * Start in the middle, the power key at the right end */
    int kh = mm(40);
    L.pill_w = mm(50);
    L.pill_h = mm(22);
    L.q_d = mm(26);
    /* the main row: the d-pad as wide as the room left of B, clear of the
     * screen's edge (a thumb rolling off the panel loses it), and A and B */
    int cluster = D + dy + lab + L.cap;
    L.a_cx = w - m - D / 2;
    L.b_cx = L.a_cx - D * 115 / 100;
    int left = mm(30), right = L.b_cx - D / 2 - mm(30);
    L.dpad_w = MIN(right - left, mm(190));
    L.dpad_h = mm(120);
    L.row_h = MAX(L.dpad_h, cluster);
    L.fit = L.top = h - (m + kh + mm(10) + L.row_h + mm(5));

    int ky = L.top + m + kh / 2;
    L.sel_cx = w / 2 - mm(25) - L.pill_w / 2;
    L.start_cx = w / 2 + mm(25) + L.pill_w / 2;
    L.sel_cy = L.start_cy = ky;
    L.q_cx = w - m - L.q_d / 2;
    L.q_cy = ky;
    L.keys_bottom = L.top + m + kh;

    L.row_top = L.keys_bottom + mm(10);
    L.dpad_cx = left + L.dpad_w / 2;
    L.dpad_cy = L.row_top + L.row_h / 2;
    int ytop = L.row_top + (L.row_h - cluster) / 2;
    L.a_cy = ytop + D / 2;
    L.b_cy = L.a_cy + dy;
}

static int dist2(int x, int y, int cx, int cy)
{
    return (x - cx) * (x - cx) + (y - cy) * (y - cy);
}

/* the keys (all but the d-pad) a finger at (x, y) is on: in the small
 * keys' row, each one's span and a margin either side; below it, A and B */
static unsigned key_at(int x, int y)
{
    if (y < L.keys_bottom)
    {
        int mx = mm(6);
        if (abs(x - L.sel_cx) <= L.pill_w / 2 + mx)
            return OSP_SELECT;
        if (abs(x - L.start_cx) <= L.pill_w / 2 + mx)
            return OSP_START;
        if (abs(x - L.q_cx) <= L.q_d / 2 + mx)
            return OSP_QUIT;
        return 0;
    }
    /* A and B: the nearer centre within 1.5 radii; the zones are bigger
     * than the keys and meet on their bisector */
    int ra = L.d * 75 / 100;
    int da = dist2(x, y, L.a_cx, L.a_cy), db = dist2(x, y, L.b_cx, L.b_cy);
    if (da <= db && da <= ra * ra)
        return OSP_A;
    if (db < da && db <= ra * ra)
        return OSP_B;
    return 0;
}

/* the d-pad's zone: the pad left of the gap between it and B, the small
 * keys' row too where it has no key */
static bool on_dpad(int x)
{
    return x < (L.dpad_cx + L.dpad_w / 2 + L.b_cx - L.d / 2) / 2;
}

/* the direction a d-pad finger at (x, y) holds: by its angle to the
 * centre, each arm 30 degrees either side, a diagonal (two) between;
 * none in the middle */
static unsigned dpad_dir(int x, int y)
{
    int dx = x - L.dpad_cx, dy = y - L.dpad_cy;
    int dead = MIN(L.dpad_w, L.dpad_h) * 9 / 100;
    if (dx * dx + dy * dy < dead * dead)
        return 0;
    int ax = abs(dx), ay = abs(dy);
    unsigned h = dx < 0 ? OSP_LEFT : OSP_RIGHT;
    unsigned v = dy < 0 ? OSP_UP : OSP_DOWN;
    if (ay * 1000 < ax * 577)       /* tan 30 degrees */
        return h;
    if (ax * 1000 < ay * 577)
        return v;
    return h | v;
}

unsigned onscreen_pad_hit(int x, int y)
{
    if (!L.w || y < L.top || y >= L.h || x < 0 || x >= L.w)
        return 0;
    unsigned k = key_at(x, y);
    if (k)
        return k;
    return on_dpad(x) ? dpad_dir(x, y) : 0;
}

void onscreen_pad_enable(int top)
{
    if (!L.w)
        layout(LCD_WIDTH, LCD_HEIGHT, LCD_DPI);
    if (top > 0)
        L.top = MIN(top, L.fit);
    held = 0;
    enabled = top > 0;
#ifndef TOUCHSCREEN_POINTS
    if (enabled && !mode_held)
    {
        game_mode = touchscreen_get_mode();
        mode_held = true;
        touchscreen_set_mode(TOUCHSCREEN_POINT);
    }
    else if (!enabled && mode_held)
    {
        mode_held = false;
        touchscreen_set_mode(game_mode);
    }
#endif
    request = top > 0 ? 1 : -1;     /* one write: the tick takes it whole */
}

bool onscreen_pad_enabled(void)
{
    return enabled;
}

const struct onscreen_pad_layout *onscreen_pad_layout(void)
{
    if (!L.w)
        layout(LCD_WIDTH, LCD_HEIGHT, LCD_DPI);
    return &L;
}

unsigned onscreen_pad_held(void)
{
    return held;
}

static int to_buttons(unsigned m)
{
    int b = 0;
    if (m & OSP_UP)     b |= BUTTON_PAD_UP;
    if (m & OSP_DOWN)   b |= BUTTON_PAD_DOWN;
    if (m & OSP_LEFT)   b |= BUTTON_PAD_LEFT;
    if (m & OSP_RIGHT)  b |= BUTTON_PAD_RIGHT;
    if (m & OSP_A)      b |= BUTTON_PAD_A;
    if (m & OSP_B)      b |= BUTTON_PAD_B;
    if (m & OSP_START)  b |= BUTTON_PAD_MENU;   /* Options: the pause menu */
    if (m & OSP_SELECT) b |= BUTTON_PAD_Y;      /* the game's extra action */
    if (m & OSP_QUIT)   b |= BUTTON_PAD_HOME;   /* PS: quit */
    return b;
}

int onscreen_pad_buttons(int btn, int data)
{
    if (request)
    {
        /* Turned on: the fingers down now are the screen's (the tap that
         * started the game). Turned off: a finger on the pad stays the
         * pad's until it lifts, so the key that closed the game or opened
         * its menu doesn't land on what is under it there */
        tick_on = request > 0;
        request = 0;
        draining = !tick_on;
        if (tick_on)
            memset(owner, OWN_SCREEN, sizeof owner);
    }
    bool on = tick_on;
#ifndef TOUCHSCREEN_POINTS
    if (mode_held && touchscreen_get_mode() != TOUCHSCREEN_POINT)
    {
        game_mode = touchscreen_get_mode();     /* the game set one */
        touchscreen_set_mode(TOUCHSCREEN_POINT);
    }
#endif
    if (!on && !draining)
        return btn;

    struct touch_point p[PAD_POINTS];
#ifdef TOUCHSCREEN_POINTS
    (void)data;
    int n = touchscreen_read_points(p, PAD_POINTS);
#else
    p[0] = (struct touch_point){ data >> 16, data & 0xffff, 0 };
    int n = (btn & (on ? BUTTON_TOUCHSCREEN : TOUCH_BITS)) ? 1 : 0;
#endif
    unsigned bits = 0, seen = 0;
    bool screen = false, pad = false;

    for (int i = 0; i < n; i++)
    {
        int id = p[i].id % IDS, x = p[i].x, y = p[i].y;
        seen |= 1u << id;
        if (owner[id] == OWN_NONE)
            owner[id] = !on || y < L.top ? OWN_SCREEN :
                        key_at(x, y) ? OWN_KEYS :
                        on_dpad(x) ? OWN_DPAD : OWN_KEYS;
        switch (owner[id])
        {
        case OWN_DPAD:
            pad = true;
            bits |= dpad_dir(x, y);
            break;
        case OWN_KEYS:
            pad = true;
            bits |= y >= L.top ? key_at(x, y) : 0;
            break;
        default:
            screen = true;
            break;
        }
    }
    /* a finger the screen owned when the pad came on, or none, until it
     * lifts: then it is no one's */
    for (int id = 0; id < IDS; id++)
        if (!(seen & (1u << id)))
            owner[id] = OWN_NONE;
    if (!on)
    {
        bits = 0;
        draining = pad;
    }
    held = bits;

    /* Events carry every button held (button_tick()), and most games
     * switch on the exact code: A pressed while a thumb holds the d-pad
     * would come as A|RIGHT and do nothing. A control pressed while
     * others are held is reported alone for SOLO_TICKS, so it arrives as
     * its own press; then the whole chord again, for games that test
     * button_status() bits (Pong's paddles) */
    unsigned report = bits, pressed = bits & ~prev_bits;
    if (pressed && (bits & ~pressed))
    {
        solo = pressed;
        solo_until = current_tick + SOLO_TICKS;
    }
    if (solo && (bits & solo) == solo && TIME_BEFORE(current_tick, solo_until))
        report = solo;
    else
        solo = 0;
    prev_bits = bits;

    /* fingers on the pad aren't touches; with one on the screen as well,
     * the touch the driver reported stays (it may be either finger's:
     * chords across the two are for the pad alone) */
    if (!screen && (on || pad))
        btn &= ~TOUCH_BITS;
#ifndef TOUCHSCREEN_POINTS
    if (screen && mode_held && game_mode == TOUCHSCREEN_BUTTON)
        btn &= ~TOUCH_BITS;
#endif
    return btn | to_buttons(report);
}
