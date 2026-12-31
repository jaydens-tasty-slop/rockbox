/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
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
/* The text word by word, for showing one at a time. */
#ifndef READER_WORDS_H
#define READER_WORDS_H

#include "layout.h"

/* A longer one comes in pieces. */
#define WORD_LETTERS  24

enum word_pause { PAUSE_NONE, PAUSE_SHORT, PAUSE_LONG };

struct word
{
    uint32_t start;                 /* in the flat text */
    int letters;                    /* without the marks on them */
    bool is_right_to_left;
    enum word_pause pause;          /* after a comma, or a sentence */
    char text[WORD_LETTERS * 4 + 1];
};

/* Reads the word at *offset or after it, and moves on. False at the end. */
bool words_next(struct layout *layout, uint32_t *offset, struct word *word);
/* Where the sentence that offset is in starts; the one before it if that is
 * only a word or two ago. */
uint32_t words_sentence_before(struct layout *layout, uint32_t offset);

#endif
