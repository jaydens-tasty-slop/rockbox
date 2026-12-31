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
/* The bookmarks in the open book. */
#ifndef READER_MARKS_H
#define READER_MARKS_H

#include "book.h"

#define MARKS_MAX        16
#define MARK_TEXT_SIZE   48

struct mark
{
    struct book_place place;
    int32_t progress;               /* in the book, in thousandths */
    char text[MARK_TEXT_SIZE];      /* how the page starts */
};

/* A book's bookmarks, as they are on the card. */
struct marks
{
    uint32_t version;
    /* Of the text, for a plain text file: when it has another size now the
     * places move along. 0 for a book of chapters. */
    uint32_t text_size;
    uint32_t count;
    struct mark marks[MARKS_MAX];
};

/* Reads the open book's into memory that is the caller's until
 * marks_forget(): then there are none. */
void marks_load(struct marks *memory);
void marks_forget(void);
int marks_count(void);
const struct mark *marks_get(int index);
/* The first bookmark on the page that shows; -1: none. */
int marks_on_page(void);

enum marks_result { MARKS_OK, MARKS_FULL, MARKS_NOT_SAVED };
enum marks_result marks_add(void);
enum marks_result marks_remove(int index);

#endif
