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
#include "key_words.h"

#ifndef HAVE_GAME_KEYS          /* else game_keys.c has them all */
/* the chord's spellings in plugin text, longest first */
static const char *const chord_words[] = {
    "Select + Up", "Select+Up", "Sel+Up", "Up + Center", "Up+Select",
};

/* the length of the chord's words at S, 0 for none; "Select+Up/Down"
 * names two chords, and Select + Down is pressed as it is */
static size_t chord_at(const char *s)
{
    for (size_t i = 0; i < ARRAYLEN(chord_words); i++) {
        size_t n = rb->strlen(chord_words[i]);
        if (!rb->strncasecmp(s, chord_words[i], n))
            return s[n] == '/' ? 0 : n;
    }
    return 0;
}

const char *menu_key_words(const char *text, char *buf, size_t size)
{
    const char *key = rb->key_text(KEY_TEXT_MENU);
    size_t klen = rb->strlen(key), pos = 0;
    bool changed = false;

    if (!klen || !size)
        return text;
    for (const char *s = text; *s; ) {
        size_t n = chord_at(s);
        const char *from = n ? key : s;
        size_t len = n ? klen : 1;

        if (pos + len >= size)
            return text;
        rb->memcpy(buf + pos, from, len);
        pos += len;
        s += n ? n : 1;
        changed |= n != 0;
    }
    buf[pos] = '\0';
    return changed ? buf : text;
}
#endif

void menu_key_words_list(char **words, size_t count, char *buf, size_t size)
{
    size_t pos = 0;

    for (size_t i = 0; i < count && pos < size; i++) {
        const char *w = menu_key_words(words[i], buf + pos, size - pos);
        if (w != words[i]) {
            words[i] = buf + pos;
            pos += rb->strlen(w) + 1;
        }
    }
}
