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
#define EXIT_HINT_UP_CENTER \
    "To leave: hold Up + Center for the menu, then choose Quit."
#define EXIT_HINT_CENTER \
    "To leave: hold Center for the menu, then choose Quit."

/*
 * A plain screen of word-wrapped text ('\n' starts a new line) that waits
 * for any key. The key is drained up to its release, so the caller doesn't
 * see it. Returns true if USB was connected, false otherwise.
 */
bool text_screen(const char *text);

/*
 * The start screen of a plugin whose way out isn't obvious: `hint` (e.g.
 * EXIT_HINT_UP_CENTER), then "Press any key to start." Same return.
 */
bool exit_hint(const char *hint);

#endif /* _TEXT_SCREEN_H */
