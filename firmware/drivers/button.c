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

/*
 * Rockbox button functions
 */

#include <stdlib.h>
#include "config.h"
#include "system.h"
#include "button.h"
#include "kernel.h"
#include "thread.h"
#include "backlight.h"
#include "serial.h"
#include "power.h"
#include "powermgmt.h"
#if defined(HAVE_SDL)
#include <SDL.h>
#if (SDL_MAJOR_VERSION > 1)
#include "button-sdl.h"
#else
#include "button-target.h"
#endif
#endif /* HAVE_SDL */
#ifdef HAVE_REMOTE_LCD
#include "lcd-remote.h"
#endif
#if defined(HAVE_TRANSFLECTIVE_LCD) && defined(HAVE_LCD_SLEEP)
#include "lcd.h"       /* lcd_active() prototype */
#endif

#if defined(IPOD_ACCESSORY_PROTOCOL) && (defined(IPOD_COLOR) || defined(IPOD_4G) || defined(IPOD_MINI) || defined(IPOD_MINI2G))
#include "iap.h"
#endif

#if defined(HAVE_BLUETOOTH_HID) && !defined(BOOTLOADER)
#include "bluetooth.h"
#endif

#if defined(HAVE_ONSCREEN_PAD) && !defined(BOOTLOADER)
#include "onscreen_pad.h"
#endif

#if defined(HAVE_PAD_BUTTONS) && !defined(BOOTLOADER)
#if defined(BUTTON_MAIN) && (BUTTON_MAIN & BUTTON_PAD_ALL)
#error "the target's buttons overlap BUTTON_PAD_*: set BUTTON_PAD_SHIFT"
#endif
#ifdef HAVE_TOUCHSCREEN
#if ((BUTTON_TOPLEFT | BUTTON_TOPMIDDLE | BUTTON_TOPRIGHT | BUTTON_MIDLEFT | \
      BUTTON_CENTER | BUTTON_MIDRIGHT | BUTTON_BOTTOMLEFT | \
      BUTTON_BOTTOMMIDDLE | BUTTON_BOTTOMRIGHT) & BUTTON_PAD_ALL)
#error "the touch grid overlaps BUTTON_PAD_*: set BUTTON_PAD_SHIFT"
#endif
#endif
#if ((BUTTON_REL | BUTTON_REPEAT | BUTTON_TOUCHSCREEN | BUTTON_MULTIMEDIA | \
      BUTTON_REDRAW) & BUTTON_PAD_ALL)
#error "the button modifiers overlap BUTTON_PAD_*"
#endif
#endif

static long lastbtn;   /* Last valid button status */
static long last_read; /* Last button status, for debouncing/filtering */
static bool flipped;  /* buttons can be flipped to match the LCD flip */

#ifdef HAVE_BACKLIGHT /* Filter first keypress function pointer */
static bool (*keypress_filter_fn)(int, int);
#ifdef HAVE_REMOTE_LCD
static bool (*remote_keypress_filter_fn)(int, int);
#endif
#endif /* HAVE_BACKLIGHT */

#ifdef HAVE_SW_POWEROFF
static bool enable_sw_poweroff = true;
#endif

/* how long until repeat kicks in, in centiseconds */
#define REPEAT_START      (30*HZ/100)

/* The next two make repeat "accelerate", which is nice for lists
 * which begin to scroll a bit faster when holding until the
 * real list acceleration kicks in (this smooths acceleration).
 *
 * Note that touchscreen pointing events are not subject to this
 * acceleration and always use REPEAT_INTERVAL_TOUCH. That value
 * essentially determines the touchscreen polling rate.
 */

/* the speed repeat starts at, in centiseconds */
#define REPEAT_INTERVAL_START   (16*HZ/100)
/* speed repeat finishes at, in centiseconds */
#define REPEAT_INTERVAL_FINISH  (5*HZ/100)

#ifdef HAVE_POWEROFF_HOLD_TIMED
/* Power held past the usual repeat count's ~2 s: the stuck-UI backstop
 * (button_tick) */
#define POWEROFF_HOLD_TICKS     (4*HZ)
#define POWEROFF_CUT_TICKS      (15*HZ)
#endif

#ifdef HAVE_DEVLOG
#include "devlog.h"
#endif

/* repeat interval for touch events */
#define REPEAT_INTERVAL_TOUCH   (4*HZ/100)

static int lastdata = 0;
#ifdef HAVE_KEYLOCK_SCREEN_OFF
static bool keylock_dark; /* locked: other keys leave the screen out */

void button_keylock_screen_off(bool locked)
{
    keylock_dark = locked;
}
#endif
static int button_read(int *data);

#ifdef HAVE_WAKING_TOUCH
/* whatever the touch driver reports for a finger, in either of its modes */
#define TOUCH_BITS (BUTTON_TOUCHSCREEN | BUTTON_TOPLEFT | BUTTON_TOPMIDDLE | \
                    BUTTON_TOPRIGHT | BUTTON_MIDLEFT | BUTTON_CENTER | \
                    BUTTON_MIDRIGHT | BUTTON_BOTTOMLEFT | BUTTON_BOTTOMMIDDLE | \
                    BUTTON_BOTTOMRIGHT)

#ifndef HAVE_KEYLOCK_SCREEN_OFF
#define keylock_dark false      /* locked, a touch lights the screen as well */
#endif

static bool touch_only_wakes;

bool button_touch_only_wakes(void)
{
    return touch_only_wakes;
}

/* The light itself, also when an app switched it. Where the user or an app
 * has set it to be always off, touch works in the dark. */
static bool screen_is_dark(void)
{
    return !backlight_is_shown() && backlight_get_current_timeout() >= 0;
}

static void light_screen(void)
{
    backlight_on_ignore(false, 0);  /* selective backlight: no action will
                                     * come of this touch to do it */
    backlight_on();
    buttonlight_on();
    reset_poweroff_timer();
}

/* Leaves a waking touch out of the buttons read, before anyone sees it. It is
 * decided as the first finger lands, so that one held while the screen goes
 * dark goes on. On locked keys a touch does what it did: nothing. */
static int without_waking_touch(int btn)
{
    static bool was_touched;
    bool is_touched = btn & TOUCH_BITS;

    if (!is_touched)
        touch_only_wakes = false;
    else if (!was_touched && !keylock_dark && screen_is_dark())
    {
        touch_only_wakes = true;
        light_screen();
    }
    was_touched = is_touched;
    return touch_only_wakes ? btn & ~TOUCH_BITS : btn;
}
#endif

#ifdef HAVE_TOUCHSCREEN
static long last_touchscreen_touch;
#endif
#ifdef HAVE_TOUCH_FLING
/* A touch that moved goes at the next tick, so that lists track the finger
 * and see a flick whole; a still one keeps REPEAT_INTERVAL_TOUCH. A touch
 * alone: a key held with it keeps its own repeat (Power's would reach
 * POWEROFF_COUNT in 0.3 s) */
#define TOUCH_MOVED(btn, data) ((btn) == BUTTON_TOUCHSCREEN && (data) != lastdata)
#else
#define TOUCH_MOVED(btn, data) false
#endif

static void button_remote_post(void)
{
#if defined(HAS_SERIAL_REMOTE) && !defined(SIMULATOR)
    /* Post events for the remote control */
    int btn = remote_control_rx();
    if(btn)
        button_queue_try_post(btn, 0);
#endif
}

#if defined(HAVE_HEADPHONE_DETECTION)
static int hp_detect_callback(struct timeout *tmo)
{
    /* Try to post only transistions */
    const long id = tmo->data ? SYS_PHONE_PLUGGED : SYS_PHONE_UNPLUGGED;
    button_queue_post_remove_head(id, 0);

#if defined(IPOD_ACCESSORY_PROTOCOL) && (defined(IPOD_COLOR) || defined(IPOD_4G) || defined(IPOD_MINI) || defined(IPOD_MINI2G))
    if (id == SYS_PHONE_UNPLUGGED)
        iap_reset_state(IF_IAP_MP(1));
#endif

    return 0;
    /*misc.c:hp_unplug_change*/
}
#endif

#if defined(HAVE_LINEOUT_DETECTION)
static int lo_detect_callback(struct timeout *tmo)
{
    /* Try to post only transistions */
    const long id = tmo->data ? SYS_LINEOUT_PLUGGED : SYS_LINEOUT_UNPLUGGED;
    button_queue_post_remove_head(id, 0);

    return 0;
    /*misc.c:lo_unplug_change*/
}
#endif

static void check_audio_peripheral_state(void)
{
#if defined(HAVE_HEADPHONE_DETECTION)
    static struct timeout hp_detect_timeout; /* Debouncer for headphone plug/unplug */
    static bool phones_present = false;

    if (headphones_inserted() != phones_present)
    {
        /* Use the autoresetting oneshot to debounce the detection signal */
        phones_present = !phones_present;
        timeout_register(&hp_detect_timeout, hp_detect_callback,
                         HZ/2, phones_present);
    }
#endif
#if defined(HAVE_LINEOUT_DETECTION)
    static struct timeout lo_detect_timeout; /* Debouncer for lineout plug/unplug */
    static bool lineout_present = false;

    if (lineout_inserted() != lineout_present)
    {
        /* Use the autoresetting oneshot to debounce the detection signal */
        lineout_present = !lineout_present;
        timeout_register(&lo_detect_timeout, lo_detect_callback,
                         HZ/2, lineout_present);
    }
#endif
}

#ifdef HAVE_BACKLIGHT
/* disabled function is shared between Main & Remote LCDs */
static bool filter_first_keypress_disabled(int button, int data)
{
    button_queue_try_post(button, data);
    return false;
}

static bool filter_first_keypress_enabled(int button, int data)
{
#if defined(HAVE_TRANSFLECTIVE_LCD) && defined(HAVE_LCD_SLEEP)
    if (is_backlight_on(false) && lcd_active())
#else
    if (is_backlight_on(false))
#endif
    {
        return filter_first_keypress_disabled(button, data);
    }
    return true;
}

#ifdef HAVE_REMOTE_LCD
static bool filter_first_remote_keypress_enabled(int button, int data)
{
    if (is_remote_backlight_on(false)
#if defined(IRIVER_H100_SERIES) || defined(IRIVER_H300_SERIES)
        || (remote_type()==REMOTETYPE_H300_NONLCD)
#endif
    )
    {
        return filter_first_keypress_disabled(button, data);
    }
    return true;
}
#endif /* def HAVE_REMOTE_LCD */
#endif /* def HAVE_BACKLIGHT */

static void button_tick(void)
{
    static int count = 0;
    static int repeat_speed = REPEAT_INTERVAL_START;
#ifdef HAVE_SW_POWEROFF
    static int repeat_count = 0;
#endif
    static bool repeat = false;
    static bool post = false;
#ifdef HAVE_BACKLIGHT
    static bool skip_release = false;
#ifdef HAVE_REMOTE_LCD
    static bool skip_remote_release = false;
#endif
#endif
    int diff;
    int btn;
    int data = 0;

    button_remote_post();

    btn = button_read(&data);

#ifdef HAVE_POWEROFF_HOLD_TIMED
    /* The hold below is counted in posted repeats, and they stop while an
     * event nobody reads sits in the queue: with the UI thread stuck, Power
     * held did nothing. Timed here it always ends in a power-off:
     * sys_poweroff() has the power thread force it 20 s on, whatever the UI
     * does, and a hold that long cuts the power at once. A hold from
     * power-on counts only once Power has been up (-1 until then), as the
     * repeats do (button_init()). */
    static long power_held = -1;
    if (!(btn & POWEROFF_BUTTON)) {
        power_held = 0;
    } else if (power_held >= 0
#if CONFIG_CHARGING && !defined(HAVE_POWEROFF_WHILE_CHARGING)
               && !charger_inserted()
#endif
               ) {
        power_held++;
        if (power_held == POWEROFF_HOLD_TICKS && enable_sw_poweroff) {
#ifdef HAVE_DEVLOG
            dev_log("Power held %ld s: power off", power_held / HZ);
#endif
            sys_poweroff();
        }
        if (power_held == POWEROFF_CUT_TICKS) {
#ifdef HAVE_DEVLOG
            dev_log("Power held %ld s: power cut", power_held / HZ);
#endif
#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
            power_off();
#endif
        }
    }
#endif

    check_audio_peripheral_state();

    /* Find out if a key has been released */
    diff = btn ^ lastbtn;
    if(diff && (btn & diff) == 0)
    {
#ifdef HAVE_BACKLIGHT
#ifdef HAVE_REMOTE_LCD
        if(diff & BUTTON_REMOTE)
            if(!skip_remote_release)
                button_queue_try_post(BUTTON_REL | diff, data);
            else
                skip_remote_release = false;
        else
#endif
            if(!skip_release)
                button_queue_try_post(BUTTON_REL | diff, data);
            else
                skip_release = false;
#else
        button_queue_try_post(BUTTON_REL | diff, data);
#endif
    }
    else
    {
        if ( btn )
        {
            /* normal keypress */
            if ( btn != lastbtn )
            {
                post = true;
                repeat = false;
                repeat_speed = REPEAT_INTERVAL_START;
            }
            else /* repeat? */
            {

#if defined(DX50) || defined(DX90)
                /*
                    Power button on these devices reports two distinct key codes, which are
                    triggerd by a short or medium duration press. Additionlly a long duration press
                    will trigger a hard reset, which is hardwired.

                    The time delta between medium and long duration press is not large enough to
                    register here as power off repeat. A hard reset is triggered before Rockbox
                    can power off.

                    To cirumvent the hard reset, Rockbox will shutdown on the first POWEROFF_BUTTON
                    repeat. POWEROFF_BUTTON is associated with the a medium duration press of the
                    power button.
                */
                if(btn & POWEROFF_BUTTON)
                {
                    sys_poweroff();
                }
#endif

                if ( repeat )
                {
                    if (TOUCH_MOVED(btn, data))
                        count = 1;
                    if (!post)
                        count--;
                    if (count == 0) {
                        post = true;
                        /* yes we have repeat */
                        if (repeat_speed > REPEAT_INTERVAL_FINISH)
                            repeat_speed--;
#ifdef HAVE_TOUCHSCREEN
                        if(btn & BUTTON_TOUCHSCREEN)
                            repeat_speed = REPEAT_INTERVAL_TOUCH;
#endif

                        count = repeat_speed;

#ifdef HAVE_SW_POWEROFF
                        repeat_count++;
                        /* Send a SYS_POWEROFF event if we have a device
                           which doesn't shut down easily with the OFF
                           key */

                        if (enable_sw_poweroff &&
                            (btn & POWEROFF_BUTTON
#ifdef RC_POWEROFF_BUTTON
                                    || btn == RC_POWEROFF_BUTTON
#endif
                                    ) &&
#if CONFIG_CHARGING && !defined(HAVE_POWEROFF_WHILE_CHARGING)
                                !charger_inserted() &&
#endif
                                repeat_count > POWEROFF_COUNT)
                        {
                            /* Tell the main thread that it's time to
                               power off */
                            sys_poweroff();

                            /* Safety net for players without hardware
                               poweroff */
#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
                            if(repeat_count > POWEROFF_COUNT * 10)
                                power_off();
#endif
                        }
#endif
                    }
                }
                else
                {
                    ++count;
                    if (count > REPEAT_START
#ifdef HAVE_TOUCHSCREEN
                        /* For touch events we want to repost quickly since
                         * the coordinates can change */
                        || ((btn & BUTTON_TOUCHSCREEN) &&
                            count > REPEAT_INTERVAL_TOUCH)
                        || TOUCH_MOVED(btn, data)
#endif
                        )
                    {
                        post = true;
                        repeat = true;
#ifdef HAVE_SW_POWEROFF
                        repeat_count = 0;
#endif
                        /* initial repeat */
#ifdef HAVE_TOUCHSCREEN
                        if (btn & BUTTON_TOUCHSCREEN)
                            count = REPEAT_INTERVAL_TOUCH;
                        else
#endif
                        {
                            count = REPEAT_INTERVAL_START;
                        }
                    }
                }
            }
            if ( post )
            {
                if (repeat)
                {
                    /* Only post repeat events if the queue is empty,
                     * to avoid afterscroll effects. */
                    if (button_queue_try_post(BUTTON_REPEAT | btn, data))
                    {
#ifdef HAVE_BACKLIGHT
#ifdef HAVE_REMOTE_LCD
                        skip_remote_release = false;
#endif
                        skip_release = false;
#endif
                        post = false;
                        /* Need to post back/buttonlight_on() on repeat buttons */
#ifdef HAVE_BACKLIGHT
#ifdef HAVE_REMOTE_LCD
                        if (btn & BUTTON_REMOTE) {
                            remote_backlight_on();
                        }
                        else
#endif
#ifdef HAVE_KEYLOCK_SCREEN_OFF
                        if (!keylock_dark || btn == KEYLOCK_SCREEN_OFF_BUTTON)
#endif
                        {
                            backlight_on();
                            buttonlight_on();
                        }
#endif
                    }
                }
                else
                {
#ifdef HAVE_BACKLIGHT
#ifdef HAVE_REMOTE_LCD
                    if (btn & BUTTON_REMOTE) {
                        skip_remote_release = remote_keypress_filter_fn(btn, data);
                        remote_backlight_on();
                    }
                    else
#endif
#ifdef HAVE_KEYLOCK_SCREEN_OFF
                    if (keylock_dark && btn != KEYLOCK_SCREEN_OFF_BUTTON)
                    {
                        /* locked: the press leaves the screen as it is,
                         * as a phone's; action.c drops it or lets through
                         * what the advanced keylock allows */
                        skip_release = filter_first_keypress_disabled(btn, data);
                    }
                    else
#endif
                    {
                        skip_release = keypress_filter_fn(btn, data);
#ifdef HAVE_KEYLOCK_SCREEN_OFF
                        /* Power on a dark screen only lights it: its
                         * release would lock the keys (action.c) */
                        if (btn == KEYLOCK_SCREEN_OFF_BUTTON &&
                            !is_backlight_on(false))
                            skip_release = true;
#endif
                        backlight_on();
                        buttonlight_on();
                    }
#else /* no backlight, nothing to skip */
                    button_queue_try_post(btn, data);
#endif
                    post = false;
                }
                reset_poweroff_timer();
            }
        }
        else
        {
            repeat = false;
            count = 0;
        }
    }
#ifdef HAVE_STUCK_UI_WATCH
    /* a new press, if the UI has something to read for it (a press the
     * backlight's first-keypress filter ate into an empty queue has none) */
    button_stuck_tick((btn & ~lastbtn) && !button_queue_empty());
#endif
    lastbtn = btn & ~(BUTTON_REL | BUTTON_REPEAT);

    lastdata = data;
}

void button_init(void)
{
    int temp;
    /* Init used objects first */
    button_queue_init();

    /* hardware inits */
    button_init_device();

    button_read(&temp);
    lastbtn = button_read(&temp);

    reset_poweroff_timer();

    flipped = false;
#ifdef HAVE_BACKLIGHT
    set_backlight_filter_keypress(false);
#ifdef HAVE_REMOTE_LCD
    set_remote_backlight_filter_keypress(false);
#endif
#endif
#ifdef HAVE_TOUCHSCREEN
    last_touchscreen_touch = -1;
#endif
    /* Start polling last */
    tick_add_task(button_tick);
}

#ifdef BUTTON_DRIVER_CLOSE
void button_close(void)
{
    tick_remove_task(button_tick);
}
#endif /* BUTTON_DRIVER_CLOSE */

#ifdef HAVE_LCD_FLIP
/*
 * helper function to swap LEFT/RIGHT, UP/DOWN (if present)
 */
static int button_flip(int button)
{
    int newbutton = button;

    newbutton &= ~(
#if defined(BUTTON_LEFT) && defined(BUTTON_RIGHT)
        BUTTON_LEFT | BUTTON_RIGHT
#else
#warning "LEFT/RIGHT not defined!"
	 0
#endif
#if defined(BUTTON_UP) && defined(BUTTON_DOWN)
        | BUTTON_UP | BUTTON_DOWN
#endif
#if defined(BUTTON_SCROLL_BACK) && defined(BUTTON_SCROLL_FWD)
        | BUTTON_SCROLL_BACK | BUTTON_SCROLL_FWD
#endif
#if (CONFIG_KEYPAD == SANSA_C200_PAD) || (CONFIG_KEYPAD == SANSA_CLIP_PAD) ||\
    (CONFIG_KEYPAD == GIGABEAT_PAD) || (CONFIG_KEYPAD == GIGABEAT_S_PAD)
        | BUTTON_VOL_UP | BUTTON_VOL_DOWN
#endif
#if CONFIG_KEYPAD == PHILIPS_SA9200_PAD
        | BUTTON_VOL_UP | BUTTON_VOL_DOWN
        | BUTTON_NEXT | BUTTON_PREV
#endif
        );

#if defined(BUTTON_LEFT) && defined(BUTTON_RIGHT)
    if (button & BUTTON_LEFT)
        newbutton |= BUTTON_RIGHT;
    if (button & BUTTON_RIGHT)
        newbutton |= BUTTON_LEFT;
#else
#warning "LEFT/RIGHT not defined!"
#endif

#if defined(BUTTON_UP) && defined(BUTTON_DOWN)
    if (button & BUTTON_UP)
        newbutton |= BUTTON_DOWN;
    if (button & BUTTON_DOWN)
        newbutton |= BUTTON_UP;
#endif
#if defined(BUTTON_SCROLL_BACK) && defined(BUTTON_SCROLL_FWD)
    if (button & BUTTON_SCROLL_BACK)
        newbutton |= BUTTON_SCROLL_FWD;
    if (button & BUTTON_SCROLL_FWD)
        newbutton |= BUTTON_SCROLL_BACK;
#endif
#if (CONFIG_KEYPAD == SANSA_C200_PAD) || (CONFIG_KEYPAD == SANSA_CLIP_PAD) ||\
    (CONFIG_KEYPAD == GIGABEAT_PAD) || (CONFIG_KEYPAD == GIGABEAT_S_PAD)
    if (button & BUTTON_VOL_UP)
        newbutton |= BUTTON_VOL_DOWN;
    if (button & BUTTON_VOL_DOWN)
        newbutton |= BUTTON_VOL_UP;
#endif
#if CONFIG_KEYPAD == PHILIPS_SA9200_PAD
    if (button & BUTTON_VOL_UP)
        newbutton |= BUTTON_VOL_DOWN;
    if (button & BUTTON_VOL_DOWN)
        newbutton |= BUTTON_VOL_UP;
    if (button & BUTTON_NEXT)
        newbutton |= BUTTON_PREV;
    if (button & BUTTON_PREV)
        newbutton |= BUTTON_NEXT;
#endif
    return newbutton;
}

/*
 * set the flip attribute
 * better only call this when the queue is empty
 */
void button_set_flip(bool flip)
{
    if (flip != flipped) /* not the current setting */
    {
        /* avoid race condition with the button_tick() */
        int oldlevel = disable_irq_save();
        lastbtn = button_flip(lastbtn);
        flipped = flip;
        restore_irq(oldlevel);
    }
}
#endif /* HAVE_LCD_FLIP */

#ifdef HAVE_BACKLIGHT
void set_backlight_filter_keypress(bool value)
{
    if (!value)
        keypress_filter_fn = filter_first_keypress_disabled;
    else
        keypress_filter_fn = filter_first_keypress_enabled;
}
#ifdef HAVE_REMOTE_LCD
void set_remote_backlight_filter_keypress(bool value)
{
    if (!value)
        remote_keypress_filter_fn = filter_first_keypress_disabled;
    else
        remote_keypress_filter_fn = filter_first_remote_keypress_enabled;
}
#endif
#endif

/*
 * Get button pressed from hardware
 */

static int button_read(int *data)
{
#ifdef HAVE_BUTTON_DATA
    int btn = button_read_device(data);
#else
    (void) data;
    int btn = button_read_device();
#endif
    int retval;

#ifdef HAVE_WAKING_TOUCH
    btn = without_waking_touch(btn);
#endif
#if defined(HAVE_BLUETOOTH_HID) && !defined(BOOTLOADER)
    btn |= bt_hid_buttons();    /* a Bluetooth game controller or keyboard */
#endif
#if defined(HAVE_ONSCREEN_PAD) && !defined(BOOTLOADER)
    btn = onscreen_pad_buttons(btn, *data); /* fingers on the on-screen pad */
#endif

#ifdef HAVE_LCD_FLIP
    if (btn && flipped)
        btn = button_flip(btn); /* swap upside down */
#endif /* HAVE_LCD_FLIP */

#ifdef HAVE_TOUCHSCREEN
    if (btn & BUTTON_TOUCHSCREEN)
        last_touchscreen_touch = current_tick;
#endif
    /* Filter the button status. It is only accepted if we get the same
       status twice in a row. */
#ifndef HAVE_TOUCHSCREEN
    if (btn != last_read)
        retval = lastbtn;
    else
#endif
        retval = btn;
    last_read = btn;

    return retval;
}

int button_status(void)
{
#ifdef HAVE_STUCK_UI_WATCH
    button_served();
#endif
    return lastbtn;
}

#ifdef HAVE_BUTTON_DATA
int button_status_wdata(int *pdata)
{
#ifdef HAVE_STUCK_UI_WATCH
    button_served();
#endif
    *pdata = lastdata;
    return lastbtn;
}
#endif

#ifdef HAVE_TOUCHSCREEN
long touchscreen_last_touch(void)
{
    return last_touchscreen_touch;
}
#endif

#ifdef HAVE_WHEEL_ACCELERATION
/* WHEEL_ACCEL_FACTOR = 2^16 / WHEEL_ACCEL_START */
#define WHEEL_ACCEL_FACTOR (1<<16)/WHEEL_ACCEL_START
/**
 * data:
 *    [31] Use acceleration
 * [30:24] Message post count (skipped + 1) (1-127)
 *  [23:0] Velocity - degree/sec
 *
 * WHEEL_ACCEL_FACTOR:
 * Value in degree/sec -- configurable via settings -- above which
 * the accelerated scrolling starts. Factor is internally scaled by
 * 1<<16 in respect to the following 32bit integer operations.
 */
int button_apply_acceleration(const unsigned int data)
{
    int delta = (data >> 24) & 0x7f;

    if ((data & (1 << 31)) != 0)
    {
        /* read driver's velocity from data */
        unsigned int v = data & 0xffffff;

        /* v = 28.4 fixed point */
        v = (WHEEL_ACCEL_FACTOR * v)>>(16-4);

        /* Calculate real numbers item to scroll based upon acceleration
         * setting, use correct roundoff */
#if   (WHEEL_ACCELERATION == 1)
        v = (v*v     + (1<< 7))>> 8;
#elif (WHEEL_ACCELERATION == 2)
        v = (v*v*v   + (1<<11))>>12;
#elif (WHEEL_ACCELERATION == 3)
        v = (v*v*v*v + (1<<15))>>16;
#endif

        if (v > 1)
            delta *= v;
    }

    return delta;
}
#endif /* HAVE_WHEEL_ACCELERATION */

#if (defined(HAVE_TOUCHPAD) || defined(HAVE_TOUCHSCREEN)) && !defined(HAS_BUTTON_HOLD)
void button_enable_touch(bool en)
{
#ifdef HAVE_TOUCHPAD
    touchpad_enable(en);
#endif
#ifdef HAVE_TOUCHSCREEN
    touchscreen_enable(en);
#endif
}
#endif

#ifdef HAVE_SW_POWEROFF
void button_set_sw_poweroff_state(bool en) {
    enable_sw_poweroff = en;
}

bool button_get_sw_poweroff_state() {
    return enable_sw_poweroff;
}
#endif
