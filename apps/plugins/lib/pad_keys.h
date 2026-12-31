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
#ifndef _PLUGIN_LIB_PAD_KEYS_H_
#define _PLUGIN_LIB_PAD_KEYS_H_

#include "plugin.h"

#ifdef HAVE_ONSCREEN_PAD
/* The pad's directions in a button status, as the caller's own bits */
static inline unsigned pad_directions(long status, unsigned up, unsigned down,
                                      unsigned left, unsigned right)
{
    return (status & BUTTON_PAD_UP    ? up    : 0) |
           (status & BUTTON_PAD_DOWN  ? down  : 0) |
           (status & BUTTON_PAD_LEFT  ? left  : 0) |
           (status & BUTTON_PAD_RIGHT ? right : 0);
}

/* The keys a button event newly presses: each event has every key held. down
 * is the caller's, the keys held as the events so far left them. */
static inline unsigned pad_pressed(unsigned *down, long event)
{
    unsigned keys = event & ~(BUTTON_REL | BUTTON_REPEAT);

    if (event & BUTTON_REL)
    {
        *down &= ~keys;
        return 0;
    }
    /* a release that was cleared from the queue */
    *down &= rb->button_status();
    unsigned pressed = keys & ~*down;
    *down |= keys;
    return pressed;
}

/* The player's own keys that are the pad's Start in a game (pad_game.h):
 * Power, whichever code it sends, and Back where it is another key. Held,
 * Power still switches the player off: the button driver sees to that. */
#define PAD_MENU_KEYS (BUTTON_POWER | BUTTON_BACK)

static inline bool is_menu_key(long event)
{
    return !IS_SYSEVENT(event) && !(event & BUTTON_MULTIMEDIA) &&
           (event & PAD_MENU_KEYS);
}

/* The same words in every game's help */
#define PAD_HELP_MENU  "Start, or the player's Power key held, opens the menu."
#define PAD_HELP_LEAVE "The power sign on the pad leaves the game."
/* Lines to put before the game's own help */
#define PAD_KEYS_HELP \
    "The pad below the game has its keys.", PAD_HELP_MENU, PAD_HELP_LEAVE, ""
#endif

#endif
