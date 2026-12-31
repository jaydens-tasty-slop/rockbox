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
#ifndef _BUTTON_H_
#define _BUTTON_H_

#include <stdbool.h>
#include <inttypes.h>
#include "config.h"
#if defined(CHECKWPS) || !defined(__PCTOOL__)
#include "button-target.h"

#if defined(HAVE_KEYLOCK_SCREEN_OFF) && !defined(KEYLOCK_SCREEN_OFF_BUTTON)
/* the key whose tap locks with the screen out and whose press unlocks */
#define KEYLOCK_SCREEN_OFF_BUTTON BUTTON_POWER
#endif
#endif

#ifdef HAVE_KEYLOCK_SCREEN_OFF
/* the keys are locked (apps/action.c): only KEYLOCK_SCREEN_OFF_BUTTON's
 * press lights the screen, as a phone's */
void button_keylock_screen_off(bool locked);
#endif

#ifdef HAVE_WAKING_TOUCH
/* the fingers on the glass lit the screen, and count for nothing until all
 * of them have lifted */
bool button_touch_only_wakes(void);
#endif

#ifndef BUTTON_REMOTE
# define BUTTON_REMOTE 0
#endif

void button_init_device(void);
#ifdef HAVE_BUTTON_DATA
int button_read_device(int *);
#else
int button_read_device(void);
#endif

#ifdef HAS_BUTTON_HOLD
bool button_hold(void);
#endif
#ifdef HAS_REMOTE_BUTTON_HOLD
bool remote_button_hold(void);
#endif

void button_init (void) INIT_ATTR;
void button_close(void);

int button_status(void);
#ifdef HAVE_BUTTON_DATA
int button_status_wdata(int *pdata);
#endif

void button_set_flip(bool flip); /* turn 180 degrees */
#ifdef HAVE_BACKLIGHT
void set_backlight_filter_keypress(bool value);
#ifdef HAVE_REMOTE_LCD
void set_remote_backlight_filter_keypress(bool value);
#endif
#endif

/* button queue functions (in button_queue.c) */
void button_queue_init(void);
void button_queue_post(long id, intptr_t data);
void button_queue_post_remove_head(long id, intptr_t data);
bool button_queue_try_post(long button, int data);
int button_queue_count(void);
bool button_queue_empty(void);
bool button_queue_full(void);
void button_clear_queue(void);
void button_clear_pressed(void);
long button_get(bool block);
long button_get_w_tmo(int ticks);
#ifdef HAVE_SPLASH_ON_UI_THREAD
/* sleep that a new press, a hold or a system event ends; the event stays queued */
void button_wait_press(int ticks);
#endif
intptr_t button_get_data(void);
#ifdef HAVE_TOUCH_FLING
/* when the last event from button_get() was posted */
long button_get_tick(void);
#endif
#ifdef HAVE_STUCK_UI_WATCH
/* The stuck-UI watch (button_queue.c): a key press nothing serves */
void button_stuck_tick(bool pressed);
void button_served(void);
#ifdef HAVE_STUCK_UI_TRIP
long button_ui_stuck(void);
#endif
#ifdef HAVE_DEVLOG
#define STUCK_UI_LOG                /* dev builds measure it too */
void button_stuck_stats(unsigned *trips, long *longest_s, bool reset);
#endif
#endif

#ifdef HAVE_HEADPHONE_DETECTION
bool headphones_inserted(void);
#endif
#ifdef HAVE_LINEOUT_DETECTION
bool lineout_inserted(void);
#endif
#ifdef HAVE_WHEEL_POSITION
int wheel_status(void);
void wheel_send_events(bool send);
#endif

#ifdef HAVE_WHEEL_ACCELERATION
int button_apply_acceleration(const unsigned int data);
#endif

#define BUTTON_NONE         0x00000000

/* Button modifiers */
#define BUTTON_REL          0x02000000
#define BUTTON_REPEAT       0x04000000
/* Special buttons */
#define BUTTON_TOUCHSCREEN  0x08000000
#define BUTTON_MULTIMEDIA   0x10000000
#define BUTTON_REDRAW       0x20000000

#ifdef HAVE_PAD_BUTTONS
/* A game controller's buttons (Bluetooth HID, firmware/bluetooth/hid.c, a
 * touch target's on-screen pad, or a player's own keys while a game runs,
 * HAVE_GAME_KEYS),
 * named by place as on most controllers: A bottom, B right, X left, Y top
 * (DualShock 4: cross, circle, square, triangle). A keyboard's keys map
 * onto them too. Its d-pad and left stick hold the target's own directions
 * (BUTTON_PAD_UP..RIGHT). Keymaps and plugins act on them under
 * HAVE_PAD_BUTTONS; a target whose buttons reach these bits moves them
 * with BUTTON_PAD_SHIFT, and may define BUTTON_PAD_HOME (the eleventh name)
 * and the four directions itself. */
#ifndef BUTTON_PAD_SHIFT
#define BUTTON_PAD_SHIFT    13
#endif
#define BUTTON_PAD_A        (0x001 << BUTTON_PAD_SHIFT) /* Enter, Space */
#define BUTTON_PAD_B        (0x002 << BUTTON_PAD_SHIFT) /* Esc, Backspace */
#define BUTTON_PAD_X        (0x004 << BUTTON_PAD_SHIFT)
#define BUTTON_PAD_Y        (0x008 << BUTTON_PAD_SHIFT)
#define BUTTON_PAD_L1       (0x010 << BUTTON_PAD_SHIFT) /* Page Up */
#define BUTTON_PAD_R1       (0x020 << BUTTON_PAD_SHIFT) /* Page Down */
#define BUTTON_PAD_L2       (0x040 << BUTTON_PAD_SHIFT)
#define BUTTON_PAD_R2       (0x080 << BUTTON_PAD_SHIFT)
#define BUTTON_PAD_MENU     (0x100 << BUTTON_PAD_SHIFT) /* Options; menu key */
#define BUTTON_PAD_VIEW     (0x200 << BUTTON_PAD_SHIFT) /* Share; Tab */
#ifndef BUTTON_PAD_HOME
#define BUTTON_PAD_HOME     (0x400 << BUTTON_PAD_SHIFT) /* PS; Home */
#endif
#define BUTTON_PAD_ALL      (BUTTON_PAD_A | BUTTON_PAD_B | BUTTON_PAD_X | \
                             BUTTON_PAD_Y | BUTTON_PAD_L1 | BUTTON_PAD_R1 | \
                             BUTTON_PAD_L2 | BUTTON_PAD_R2 | BUTTON_PAD_MENU | \
                             BUTTON_PAD_VIEW | BUTTON_PAD_HOME)
#ifndef BUTTON_PAD_UP
#define BUTTON_PAD_UP       BUTTON_UP
#endif
#ifndef BUTTON_PAD_DOWN
#define BUTTON_PAD_DOWN     BUTTON_DOWN
#endif
#ifndef BUTTON_PAD_LEFT
#define BUTTON_PAD_LEFT     BUTTON_LEFT
#endif
#ifndef BUTTON_PAD_RIGHT
#define BUTTON_PAD_RIGHT    BUTTON_RIGHT
#endif
#endif /* HAVE_PAD_BUTTONS */

#define BUTTON_MULTIMEDIA_PLAYPAUSE (BUTTON_MULTIMEDIA|0x01)
#define BUTTON_MULTIMEDIA_STOP      (BUTTON_MULTIMEDIA|0x02)
#define BUTTON_MULTIMEDIA_PREV      (BUTTON_MULTIMEDIA|0x04)
#define BUTTON_MULTIMEDIA_NEXT      (BUTTON_MULTIMEDIA|0x08)
#define BUTTON_MULTIMEDIA_REW       (BUTTON_MULTIMEDIA|0x10)
#define BUTTON_MULTIMEDIA_FFWD      (BUTTON_MULTIMEDIA|0x20)
#define BUTTON_MULTIMEDIA_VOLUME_UP   (BUTTON_MULTIMEDIA|0x40)
#define BUTTON_MULTIMEDIA_VOLUME_DOWN (BUTTON_MULTIMEDIA|0x80)

#define BUTTON_MULTIMEDIA_ALL       (BUTTON_MULTIMEDIA_PLAYPAUSE| \
                                     BUTTON_MULTIMEDIA_STOP| \
                                     BUTTON_MULTIMEDIA_PREV| \
                                     BUTTON_MULTIMEDIA_NEXT| \
                                     BUTTON_MULTIMEDIA_REW | \
                                     BUTTON_MULTIMEDIA_FFWD| \
                                     BUTTON_MULTIMEDIA_VOLUME_UP| \
                                     BUTTON_MULTIMEDIA_VOLUME_DOWN)

#ifdef HAVE_TOUCHSCREEN
long touchscreen_last_touch(void);

#if (!defined(BUTTON_TOPLEFT) || !defined(BUTTON_TOPMIDDLE) \
 || !defined(BUTTON_TOPRIGHT) || !defined(BUTTON_MIDLEFT) \
 || !defined(BUTTON_CENTER) || !defined(BUTTON_MIDRIGHT) \
 || !defined(BUTTON_BOTTOMLEFT) || !defined(BUTTON_BOTTOMMIDDLE) \
 || !defined(BUTTON_BOTTOMRIGHT)) && !defined(__PCTOOL__)
#error Touchscreen button mode BUTTON_* defines not set up correctly
#endif

#include "touchscreen.h"
#endif

#ifdef HAVE_TOUCHPAD
#include "touchpad.h"
#endif

#if (defined(HAVE_TOUCHPAD) || defined(HAVE_TOUCHSCREEN)) && !defined(HAS_BUTTON_HOLD)
void button_enable_touch(bool en);
#endif

#ifdef HAVE_SW_POWEROFF
void button_set_sw_poweroff_state(bool en);
bool button_get_sw_poweroff_state(void);
#endif

#endif /* _BUTTON_H_ */
