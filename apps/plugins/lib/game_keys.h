/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 jaydens-tasty-slop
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
#ifndef GAME_KEYS_H
#define GAME_KEYS_H

#include "plugin.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef HAVE_GAME_KEYS
/*
 * The games written for the YP3's five keys press a console's buttons with
 * Select and chords of it, by a table of rules. Where the player has keys for
 * A and B (HAVE_GAME_KEYS, the driver gives them as BUTTON_PAD_A and _B) the
 * rules see the directions alone, and BUTTON_SELECT, the centre pressed
 * short, is the button that is left.
 */
struct game_rule {
    uint8_t keys;       /* BUTTON_SELECT and directions; 0 ends the table */
    uint8_t out;        /* the console's buttons */
};
/* A rule's Select held, or let go before that, in place of BUTTON_SELECT or
 * with it */
#define GAME_RULE_LONG  0x20
#define GAME_RULE_TAP   0x40

struct game_buttons {
    const struct game_rule *rules;
    uint8_t a, b;       /* the console's buttons on Menu and on Back */
};

/* The console's buttons for a short press of the centre: what only a chord
 * gave (a third button, or A and B at once), else what Select gives */
unsigned game_center(const struct game_buttons *game);

/* From here on menu_key_words() (key_words.h) names these keys for the
 * game's. Without it Select is Menu. */
void game_key_names(const struct game_buttons *game);

/* A hint_strip.h hint with menu_key_words()' names, copied into BUF, its
 * lines broken to fit the screen */
const char *game_hint(const char *hint, char *buf, size_t size);
#endif

#ifdef __cplusplus
}
#endif
#endif /* GAME_KEYS_H */
