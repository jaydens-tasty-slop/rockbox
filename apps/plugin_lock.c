/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 the Rockbox contributors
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
#include <string.h>
#include "action.h"
#include "audio.h"
#include "button.h"
#include "kernel.h"
#include "lcd.h"
#include "misc.h"
#include "pcm_mixer.h"
#include "pathfuncs.h"
#include "plugin_lock.h"

#define KEY KEYLOCK_SCREEN_OFF_BUTTON

/* These play, record, convert or keep time, and go on while locked. Apps of
 * lib/ui say for themselves what goes on (ui_lock.c) */
static const char * const keep_running[] =
{
    "alarmclock", "battery_bench", "countdown_timer", "lrcplayer",
    "metronome", "midi", "midi2wav", "mikmod", "mp3_encoder", "mpegplayer",
    "stopwatch", "test_codec", "video", "videoplayer", "wav2wv",
};

static enum
{
    KEY_UP,         /* or its press was the plugin's */
    KEY_TO_LOCK,    /* down: let go, it locks */
    KEY_UNLOCKED,   /* down, and it has unlocked */
    KEY_IS_PLUGINS, /* held */
} key;
#define LIT_AGAIN (HZ / 2)  /* longer than the display takes */

static long key_repeat;     /* the repeat that made it a hold, to be read next */
static bool keeps_running;
static bool lift_first;     /* what is down since the unlocking counts not */
static bool standing;       /* still, since: */
static long standing_since;
static long stood;

static bool keeps_running_by_name(const char *plugin)
{
    const char *name = strrchr(plugin, PATH_SEPCH);

    name = name ? name + 1 : plugin;
    for (unsigned i = 0; i < ARRAYLEN(keep_running); i++)
    {
        size_t len = strlen(keep_running[i]);
        if (!strncmp(name, keep_running[i], len) &&
            !strcmp(name + len, ".rock"))
            return true;
    }
    return false;
}

void plugin_lock_begin(const char *plugin)
{
    plugin_lock_end();
    keeps_running = keeps_running_by_name(plugin);
}

void plugin_lock_end(void)
{
    /* held, it left the plugin: the rest of it is none of the menus' */
    if (key == KEY_IS_PLUGINS && (button_status() & KEY))
        action_used_up(KEY);
    key = KEY_UP;
    key_repeat = BUTTON_NONE;
    keeps_running = lift_first = standing = false;
    stood = 0;
}

void plugin_keeps_running_locked(bool on)
{
    keeps_running = on;
}

bool plugin_is_locked(void)
{
    return is_keys_locked();
}

long plugin_locked_ticks(void)
{
    return stood + (standing ? current_tick - standing_since : 0);
}

static void lock(bool on)
{
    action_lock_screen_off(on);
    lift_first = !on;
}

/* Power's part of the lock; false: the event is none of its */
static bool take_key(long button)
{
    bool locked = is_keys_locked();

    if ((button & SYS_EVENT) ||
        (button & ~(BUTTON_REPEAT | BUTTON_REL)) != KEY)
        return false;
    if (button & BUTTON_REL)
    {
        if (key == KEY_IS_PLUGINS)
        {
            key = KEY_UP;
            return false;
        }
        if (key == KEY_TO_LOCK && !locked)
            lock(true);
        key = KEY_UP;
    }
    else if (button & BUTTON_REPEAT)
    {
        return key != KEY_IS_PLUGINS;
    }
    else if (locked)
    {
        lock(false);
        key = KEY_UNLOCKED;
    }
    else
        key = KEY_TO_LOCK;
    return true;
}

/* A plugin's sound has nobody to fill its buffer while it stands still. Music
 * of the core's plays on. */
static bool pause_sound(void)
{
    if (audio_status() ||
        mixer_channel_status(PCM_MIXER_CHAN_PLAYBACK) != CHANNEL_PLAYING)
        return false;
    mixer_channel_play_pause(PCM_MIXER_CHAN_PLAYBACK, false);
    return true;
}

/* The plugin gets these, and leaves */
static bool ends_plugins(long event)
{
    return event == SYS_USB_CONNECTED || event == SYS_POWEROFF ||
           event == SYS_REBOOT;
}

/* Until the lock ends or a system event comes that the plugin has to see. The
 * others are handled here: a game would play on for a moment at each */
static long stand_still(void)
{
    bool paused = pause_sound();
    long button = BUTTON_NONE;

    if (!standing)
    {
        standing = true;
        standing_since = current_tick;
    }
    while (is_keys_locked())
    {
        button = button_get_w_tmo(TIMEOUT_BLOCK);
        if (ends_plugins(button))
            break;
        if (button & SYS_EVENT)
            default_event_handler(button);
        else
            take_key(button);
        button = BUTTON_NONE;
    }
    if (!is_keys_locked())
    {
        /* its next picture is to be seen */
        for (int i = 0; i < LIT_AGAIN && !lcd_active(); i++)
            sleep(1);
        stood += current_tick - standing_since;
        standing = false;
    }
    if (paused)
        mixer_channel_play_pause(PCM_MIXER_CHAN_PLAYBACK, true);
    return button;
}

long plugin_lock_button_get(int ticks)
{
    long end = current_tick + ticks;

    if (key_repeat != BUTTON_NONE)
    {
        long button = key_repeat;
        key_repeat = BUTTON_NONE;
        return button;
    }
    /* A dark display's lcd_update() returns at once: a game that never sleeps
     * would leave no time to the threads that light it */
    if (!lcd_active())
        yield();
    while (1)
    {
        if (is_keys_locked() && !keeps_running)
            return stand_still();

        long button = button_get_w_tmo(ticks);
        if (button == BUTTON_NONE ||
            (button & (SYS_EVENT | BUTTON_MULTIMEDIA)))
            return button;
        if (button == (KEY | BUTTON_REPEAT) &&
            (key == KEY_TO_LOCK || key == KEY_UNLOCKED))
        {
            key = KEY_IS_PLUGINS;
            key_repeat = button;
            return KEY;
        }

        bool was_locked = is_keys_locked();
        if (!take_key(button) && !was_locked)
            return button;
        /* one that keeps running sees at once that it has changed */
        if (keeps_running && was_locked != is_keys_locked())
            return BUTTON_NONE;
        if (ticks > 0)
            ticks = MAX(end - current_tick, 0);
    }
}

int plugin_lock_status(int buttons)
{
    if (buttons == BUTTON_NONE)
        lift_first = false;
    if (is_keys_locked() || lift_first)
        return BUTTON_NONE;
    return key == KEY_IS_PLUGINS ? buttons : buttons & ~KEY;
}

/* Some games clear the queue at every frame: Power's tap counts there too */
void plugin_lock_clear_queue(void)
{
    while (button_queue_count())
        take_key(button_get_w_tmo(TIMEOUT_NOBLOCK));
}
