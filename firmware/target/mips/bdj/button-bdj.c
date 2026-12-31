/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox Project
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
#include "syscall-bdj.h"

/* Bits of BDJ_BUTTON_POLL, in the order of docs/abi.md. Players differ in the
 * keys they pass on, so everything important has at least two of them. */
static const unsigned short remote_keys[] =
{
    BUTTON_UP, BUTTON_DOWN, BUTTON_LEFT, BUTTON_RIGHT,
    BUTTON_SELECT,      /* OK */
    BUTTON_PLAY,        /* play/pause */
    BUTTON_POWER,       /* stop; held it leaves the disc */
    BUTTON_NEXT,        /* next chapter */
    BUTTON_PREV,        /* previous chapter */
    BUTTON_NEXT,        /* fast forward */
    BUTTON_PREV,        /* rewind */
    BUTTON_MENU,        /* red */
    0,                  /* green: a long press, below */
    0,                  /* yellow: a long press, below */
    BUTTON_BACK,        /* blue */
    BUTTON_MENU,        /* pop-up menu */
    BUTTON_PLAY,        /* 0 */
    BUTTON_BACK,        /* 1 */
    BUTTON_UP,          /* 2 */
    BUTTON_MENU,        /* 3 */
    BUTTON_LEFT,        /* 4 */
    BUTTON_SELECT,      /* 5 */
    BUTTON_RIGHT,       /* 6 */
    BUTTON_VOL_DOWN,    /* 7 */
    BUTTON_DOWN,        /* 8 */
    BUTTON_VOL_UP,      /* 9 */
    BUTTON_BACK,        /* return */
};

#define KEY_GREEN   (1 << 12)
#define KEY_YELLOW  (1 << 13)

/* Long presses are awkward on remotes that repeat instead of holding, so two
 * keys stand for one: green is a held OK (the context menu) and yellow a held
 * menu (the quick screen). */
#define LONG_PRESS_TICKS    (HZ * 7 / 10)

static int long_press_button;
static long long_press_end;

void button_init_device(void)
{
}

static int long_press(int keys)
{
    static int last_keys;
    int pressed = keys & ~last_keys;
    last_keys = keys;

    if (pressed & (KEY_GREEN | KEY_YELLOW))
    {
        long_press_button = pressed & KEY_GREEN ? BUTTON_SELECT : BUTTON_MENU;
        long_press_end = current_tick + LONG_PRESS_TICKS;
    }
    else if (long_press_button && TIME_AFTER(current_tick, long_press_end))
        long_press_button = 0;

    return long_press_button;
}

int button_read_device(void)
{
    int keys = bdj_syscall(BDJ_BUTTON_POLL, 0, 0, 0);
    int buttons = long_press(keys);

    for (unsigned int i = 0; i < ARRAYLEN(remote_keys); i++)
    {
        if (keys & (1 << i))
            buttons |= remote_keys[i];
    }
    return buttons;
}
