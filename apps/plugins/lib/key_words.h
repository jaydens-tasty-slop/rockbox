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
#ifndef _KEY_WORDS_H
#define _KEY_WORDS_H

#include "plugin.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef HAVE_KEY_TEXT
/*
 * TEXT with the keypad's Select + Up (written "Select + Up", "SELECT+UP",
 * "Sel+Up" or "Up + Center") named as this board presses it in plugins,
 * key_text(KEY_TEXT_MENU) (the YP3-V: "Vol+"), copied into BUF. TEXT
 * itself where the chord is pressed as it is, where TEXT doesn't name it
 * (or names it with another, "Select+Up/Down"), or where the result
 * wouldn't fit SIZE.
 */
const char *menu_key_words(const char *text, char *buf, size_t size);
/* menu_key_words() on each of COUNT words (display_text's), the rewritten
 * ones moved into BUF, which must stay as long as WORDS does; a word that
 * doesn't fit is left as it is */
void menu_key_words_list(char **words, size_t count, char *buf, size_t size);
#else
static inline const char *menu_key_words(const char *text, char *buf,
                                         size_t size)
{
    (void)buf;
    (void)size;
    return text;
}
static inline void menu_key_words_list(char **words, size_t count,
                                       char *buf, size_t size)
{
    (void)words;
    (void)count;
    (void)buf;
    (void)size;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* _KEY_WORDS_H */
