/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 Jayden Milne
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
#ifndef _TEXT_SCREEN_H
#define _TEXT_SCREEN_H

#include "plugin.h"

/* The usual ways out of a game's play screen on this keypad */
#ifdef TS17_LARK
/* the TS17's ring can't chord: these games take a tap of on/off instead */
#define EXIT_HINT_UP_CENTER \
    "To leave: tap the on/off button for the menu, then choose Quit."
#elif defined(HAVE_GAME_KEYS)
#define EXIT_HINT_UP_CENTER EXIT_HINT_CENTER
#else
#define EXIT_HINT_UP_CENTER \
    "To leave: hold Up + Center for the menu, then choose Quit."
#endif
#define EXIT_HINT_DOWN_CENTER \
    "To leave: hold Down + Center for the menu, then choose Quit."
#define EXIT_HINT_CENTER \
    "To leave: hold Center for the menu, then choose Quit."

/* The end of a text for text_screen() about files a game can't run without */
#ifdef HAVE_TOUCHSCREEN
#define MISSING_FILES_END "\n\nTap the screen to go back."
#else
#define MISSING_FILES_END "\n\nPress a key to go back."
#endif

/*
 * A plain screen of word-wrapped text ('\n' starts a new line) that waits
 * for any key. The key is drained up to its release, so the caller doesn't
 * see it. Returns true if USB was connected, false otherwise.
 */
bool text_screen(const char *text);

enum text_screen_result {
    TEXT_SCREEN_KEYS,       /* the keys were pressed */
    TEXT_SCREEN_TIMEOUT,
    TEXT_SCREEN_USB,        /* USB was connected */
};

/*
 * The same screen, but only `keys` held together (e.g. BUTTON_UP |
 * BUTTON_LEFT), or any one key of `alt` (0: none), dismiss it, other keys
 * doing nothing; it goes by itself after `timeout` ticks.
 */
enum text_screen_result text_screen_keys(const char *text, int keys, int alt,
                                        int timeout);

/*
 * The start screen of a plugin whose way out isn't obvious: `hint` (e.g.
 * EXIT_HINT_UP_CENTER), then "Press any key to start." Same return.
 */
bool exit_hint(const char *hint);

#endif /* _TEXT_SCREEN_H */
