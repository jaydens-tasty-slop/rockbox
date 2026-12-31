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
/* Finds the paragraphs in a text whose lines may be wrapped at a margin. A line
 * goes on from the one before only if its first word had no room there. When in
 * doubt a line stays one: a broken paragraph reads better than a joined poem. */
#ifndef READER_LINES_H
#define READER_LINES_H

#include "flat_text.h"

#define LINES_WIDEST   100          /* a margin past this many columns is none */
#define LINES_START    48

/* Columns that lines have, by number: the last is for all that are longer. */
struct line_statistics
{
    uint16_t lengths[LINES_WIDEST + 2];
    uint16_t needed[LINES_WIDEST + 2];  /* with the next line's first word */
    int pairs;                          /* lines that the next might go on from */
    int fresh;                          /* those where it starts like a sentence */
};

struct line
{
    int indent;
    int columns;                    /* with the indent, 0 for an empty line */
    bool alone;                     /* a heading, table row, code: nothing goes on from it */
    bool ends_wide;                 /* with a character that needs no space after it */
};

struct line_joiner
{
    struct flat_writer *writer;     /* NULL: only measures */
    struct line_statistics *statistics;
    int margin;                     /* 0: lines stay as they are */
    bool joins_all;
    bool in_fence;                  /* between two ``` */
    bool after_return;
    struct line before;
    struct line line;
    uint32_t first;                 /* the line's first character, 0 before it */
    int gap;                        /* white space since the last one */
    bool started;                   /* its first word is complete, and written */
    int start_size;
    char start[LINES_START];
};

/* Pieces of UTF-8, cut between characters. */
void lines_text(void *joiner, const char *text, int size);
void lines_finish(struct line_joiner *joiner);
/* The margin that lines are wrapped at, 0 if they don't look wrapped. */
int lines_margin(const struct line_statistics *statistics);

#endif
