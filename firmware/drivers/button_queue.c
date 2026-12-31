/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2002 by Daniel Stenberg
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
#include "system.h"
#include "kernel.h"
#include "button.h"
#if defined(HAVE_PLUGIN_CANVAS) && defined(HAVE_TOUCHSCREEN)
#include "lcd.h"
#define TOUCH_ON_CANVAS
static bool data_is_touch;
#endif
#ifdef HAVE_SDL
#include "SDL.h"
#if SDL_MAJOR_VERSION > 1
#include "window-sdl.h"
#endif
#endif

static struct event_queue button_queue SHAREDBSS_ATTR;
static intptr_t button_data; /* data value from last message dequeued */
#ifdef HAVE_SPLASH_ON_UI_THREAD
static bool key_repeats;     /* the last key event dequeued was a repeat */
#endif

#ifdef HAVE_STUCK_UI_WATCH
/* A deadlocked UI thread leaves the heartbeat running and the watchdog fed.
 * The sign looked for: a key press that nothing serves. Any key read serves
 * it, button_status() too (games that only poll), so nothing pressed or a
 * UI that still reads keys never counts. With HAVE_STUCK_UI_TRIP a press
 * unserved for STUCK_UI_TRIP stops the watchdog's feeds (button_ui_stuck());
 * dev builds also measure it: the longest wait, presses unserved past
 * STUCK_UI_LIMIT, the log. */
#define STUCK_UI_TRIP   (600*HZ)    /* the feeds stop: a release powers off */
static volatile long unserved_since;    /* the press's tick; 0: none waits */
#ifdef STUCK_UI_LOG
#include "devlog.h"
#define STUCK_UI_LIMIT  (120*HZ)    /* the measuring line: a would-trip */
#define STUCK_UI_NOTE   (30*HZ)     /* a wait the log names */
static bool stuck_counted;              /* this press past the limit */
static unsigned stuck_trips;
static long longest_wait;
#endif

/* From the tick, every tick: PRESSED, a new press waits in the queue */
void button_stuck_tick(bool pressed)
{
    long since = unserved_since;
    if (!since) {
        if (pressed)
            unserved_since = current_tick ? current_tick : 1;
    }
#ifdef STUCK_UI_LOG
    else if (!stuck_counted && current_tick - since > STUCK_UI_LIMIT) {
        stuck_counted = true;
        stuck_trips++;
        dev_log("stuck UI: would trip, a press unserved for %ld s, queue %d",
                (current_tick - since) / HZ, button_queue_count());
    }
#endif
}

void button_served(void)
{
    if (!unserved_since)
        return;     /* the usual case, cheap for games that poll */
#ifdef STUCK_UI_LOG
    int old = disable_irq_save();
    long since = unserved_since;    /* another thread may have served it */
    long waited = since ? current_tick - since : 0;
    unserved_since = 0;
    stuck_counted = false;
    if (waited > longest_wait)
        longest_wait = waited;
    restore_irq(old);
    if (waited > STUCK_UI_NOTE)
        dev_log("stuck UI: a press served after %ld s", waited / HZ);
#else
    unserved_since = 0;
#endif
}

#ifdef HAVE_STUCK_UI_TRIP
/* For the watchdog's feeds: a press unserved for STUCK_UI_TRIP, in seconds;
 * 0 while none is */
long button_ui_stuck(void)
{
    long since = unserved_since;
    return since && current_tick - since > STUCK_UI_TRIP
        ? (current_tick - since) / HZ : 0;
}
#endif
#ifdef STUCK_UI_LOG

/* For the dev shell's health line: would-trips, and the longest wait in s
 * (RESET zeroes both first, as health reset does its counters) */
void button_stuck_stats(unsigned *trips, long *longest_s, bool reset)
{
    if (reset) {
        stuck_trips = 0;
        longest_wait = 0;
    }
    *trips = stuck_trips;
    *longest_s = longest_wait / HZ;
}
#endif
#endif /* HAVE_STUCK_UI_WATCH */
#ifdef HAVE_TOUCH_FLING
/* When each event was posted: a UI thread that is late must not take a quick
 * tap for a long press, nor a swipe for a slow drag */
static long post_tick[QUEUE_LENGTH];
static long button_tick;    /* the last message dequeued's */
#endif

#ifdef HAVE_ADJUSTABLE_CPU_FREQ
static bool button_boosted = false;
static long button_unboost_tick;
#define BUTTON_UNBOOST_TMO HZ

static void button_boost(bool state)
{
    if (state)
    {
        /* update the unboost time each button_boost(true) call */
        button_unboost_tick = current_tick + BUTTON_UNBOOST_TMO;

        if (!button_boosted)
        {
            button_boosted = true;
            cpu_boost(true);
        }
    }
    else if (button_boosted && TIME_AFTER(current_tick, button_unboost_tick))
    {
        button_boosted = false;
        cpu_boost(false);
    }
}

static void button_queue_wait(struct queue_event *evp, int timeout)
{
    /* Loop once after wait time if boosted in order to unboost and wait the
       full remaining time */
    do
    {
        int ticks = timeout;

        if (ticks == TIMEOUT_NOBLOCK)
            ;
        else if (ticks > 0)
        {
            if (button_boosted && ticks > BUTTON_UNBOOST_TMO)
                ticks = BUTTON_UNBOOST_TMO;

            timeout -= ticks;
        }
        else if (button_boosted) /* TIMEOUT_BLOCK (ticks < 0) */
        {
            ticks = BUTTON_UNBOOST_TMO;
        }

        queue_wait_w_tmo(&button_queue, evp, ticks);
        if (evp->id != SYS_TIMEOUT)
        {
            /* GUI boost build gets immediate kick, otherwise at least 3
               messages had to be there */
        #ifndef HAVE_GUI_BOOST
            if (queue_count(&button_queue) >= 2)
        #endif
                button_boost(true);

            break;
        }
        button_boost(false);
    }
    while (timeout);
}
#else /* ndef HAVE_ADJUSTABLE_CPU_FREQ */
static inline void button_queue_wait(struct queue_event *evp, int timeout)
{
#if defined(__APPLE__) && (CONFIG_PLATFORM & PLATFORM_SDL)
    unsigned long initial_tick = current_tick;
    unsigned long curr_tick, remaining;
    while(true)
    {
        SDL_PumpEvents();
        queue_wait_w_tmo(&button_queue, evp, TIMEOUT_NOBLOCK);
        if (evp->id != SYS_TIMEOUT || timeout == TIMEOUT_NOBLOCK)
            return;
        else if (timeout == TIMEOUT_BLOCK)
            sleep(HZ/60);
        else
        {
            curr_tick = current_tick;
            if (!TIME_AFTER(initial_tick + timeout, curr_tick))
                return;
            remaining = ((initial_tick + timeout) - curr_tick);
            sleep(remaining < HZ/60 ? remaining : HZ/60);
        }
    }
#else
    queue_wait_w_tmo(&button_queue, evp, timeout);
#if defined(HAVE_SDL) && (SDL_MAJOR_VERSION > 1)
    sdl_window_adjust(); /* Window may have been resized */
#endif
#endif
}
#endif /* HAVE_ADJUSTABLE_CPU_FREQ */

void button_queue_post(long id, intptr_t data)
{
#ifdef HAVE_TOUCH_FLING
    int oldlevel = disable_irq_save();
    post_tick[button_queue.write & QUEUE_LENGTH_MASK] = current_tick;
#endif
    queue_post(&button_queue, id, data);
#ifdef HAVE_TOUCH_FLING
    restore_irq(oldlevel);
#endif
}

#if defined(HAVE_TOUCH_FLING) || defined(HAVE_BUTTON_QUEUE_ROOM)
#define post_event(id, data) button_queue_post(id, data)
#else
#define post_event(id, data) queue_post(&button_queue, id, data)
#endif

void button_queue_post_remove_head(long id, intptr_t data)
{
    queue_remove_from_head(&button_queue, id);
    post_event(id, data);
}

bool button_queue_try_post(long button, int data)
{
#ifdef HAVE_TOUCHSCREEN
    /* one can swipe over the scren very quickly,
     * for this to work we want to forget about old presses and
     * only respect the very latest ones */
    const bool force_post = true;
#else
    /* Only post events if the queue is empty,
     * to avoid afterscroll effects.
     * i.e. don't post new buttons if previous ones haven't been
     * processed yet - but always post releases */
    const bool force_post = button & BUTTON_REL;
#endif

    if (!queue_empty(&button_queue))
    {
        if (force_post)
            queue_remove_from_head(&button_queue, button);
        else
            return false;

#ifdef HAVE_BUTTON_QUEUE_ROOM
        /* While the UI thread is busy nobody takes these: stop before the
         * queue overflows, with room left for a release after a touch's
         * repeats, and for system events after those */
        const int room = (button & BUTTON_REL) ? QUEUE_LENGTH/4 : QUEUE_LENGTH/2;
        if (queue_count(&button_queue) >= QUEUE_LENGTH - room)
            return false;
#endif
    }

    post_event(button, data);

    /* on touchscreen we posted unconditionally */
    return true;
}

int button_queue_count(void)
{
    return queue_count(&button_queue);
}

bool button_queue_empty(void)
{
    return queue_empty(&button_queue);
}

bool button_queue_full(void)
{
    return queue_full(&button_queue);
}

void button_clear_queue(void)
{
#ifdef HAVE_STUCK_UI_WATCH
    button_served();
#endif
    queue_clear(&button_queue);
}

/* clears anything but release and sysevents */
void button_clear_pressed(void)
{
    long button;
    for (int count = queue_count(&button_queue); count > 0; count--)
    {
        button = button_get(false);
        if (button & (BUTTON_REL | SYS_EVENT))
        {
            button_queue_post(button, button_data);
        }
    }
}

long button_get_w_tmo(int ticks)
{
    struct queue_event ev;
    button_queue_wait(&ev, ticks);
#ifdef HAVE_STUCK_UI_WATCH
    button_served();    /* on the answer: a key the UI read, then a long job */
#endif

    if (ev.id == SYS_TIMEOUT)
        ev.id = BUTTON_NONE;
    else
    {
        button_data = ev.data;
#ifdef HAVE_SPLASH_ON_UI_THREAD
        if (!(ev.id & SYS_EVENT))
            key_repeats = ev.id & BUTTON_REPEAT;
#endif
#ifdef TOUCH_ON_CANVAS
        data_is_touch = !(ev.id & SYS_EVENT) && (ev.id & BUTTON_TOUCHSCREEN);
#endif
#ifdef HAVE_TOUCH_FLING
        button_tick = post_tick[(button_queue.read - 1) & QUEUE_LENGTH_MASK];
#endif
    }

    return ev.id;
}

#ifdef HAVE_SPLASH_ON_UI_THREAD
/* The events have to be taken out and queued again: while one is queued the
 * driver drops the next press. A key that repeats already is no new press: its
 * repeats are dropped, its release is only kept. The first repeat ends the
 * wait, or a hold would count as a tap. For a key pressed before the caller
 * had drawn what it shows, a second is left to read it */
void button_wait_press(int ticks)
{
    struct { long id; intptr_t data; } held[4];
    int count = 0;
    bool before = true, pressed = false;
    long end = current_tick + ticks;

    while (count < (int)ARRAYLEN(held))
    {
        int left = end - current_tick;
        if (button_queue_empty())
            before = false;
        if (left <= 0)
            break;
        bool repeats = key_repeats;
        long id = button_get_w_tmo(left);
        bool repeat = !(id & SYS_EVENT) && (id & BUTTON_REPEAT);
        if (id == BUTTON_NONE || (repeat && repeats))
            continue;
        held[count].id = id;
        held[count++].data = button_data;
        if (repeat)
        {
            key_repeats = false;    /* the caller hasn't had it */
            break;
        }
        if (!(id & SYS_EVENT) && (id & BUTTON_REL))
            continue;
        if (!before)
            break;
        if (!pressed && left > HZ)
            end = current_tick + HZ;
        pressed = true;
    }
    for (int i = 0; i < count; i++)
        button_queue_post(held[i].id, held[i].data);
}
#endif

long button_get(bool block)
{
    return button_get_w_tmo(block ? TIMEOUT_BLOCK : TIMEOUT_NOBLOCK);
}

intptr_t button_get_data(void)
{
#ifdef TOUCH_ON_CANVAS
    if (data_is_touch && lcd_canvas_is_on())
    {
        /* from the canvas's corner; beside it counts as its edge */
        int x = (button_data >> 16) - PLUGIN_CANVAS_X;
        int y = (button_data & 0xffff) - PLUGIN_CANVAS_Y;

        x = MAX(0, MIN(x, PLUGIN_CANVAS_WIDTH - 1));
        y = MAX(0, MIN(y, PLUGIN_CANVAS_HEIGHT - 1));
        return x << 16 | y;
    }
#endif
    return button_data;
}

#ifdef HAVE_TOUCH_FLING
long button_get_tick(void)
{
    return button_tick;
}
#endif

void INIT_ATTR button_queue_init(void)
{
    queue_init(&button_queue, true);
}
