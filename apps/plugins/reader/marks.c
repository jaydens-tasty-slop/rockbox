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
#include "plugin.h"
#include "divide.h"
#include "marks.h"
#include "reader_storage.h"

#define MARKS_VERSION  1

static struct marks *kept;          /* NULL: there is no page */

/* There is no page, or the card failed: what it has is better than what is here. */
static bool is_read_only = true;

int marks_count(void)
{
    return kept ? kept->count : 0;
}

const struct mark *marks_get(int index)
{
    return &kept->marks[index];
}

static bool save(void)
{
    char path[80];
    book_data_path(path, sizeof(path), "mrk");
    return storage_save(path, kept, sizeof(*kept));
}

static uint32_t present_size(void)
{
    return book_is_plain_text() ? book_text_size() : 0;
}

static void move_along(uint32_t size)
{
    for (uint32_t i = 0; i < kept->count; i++)
        kept->marks[i].place.offset = divide((uint64_t)kept->marks[i].place.offset * size,
                                              kept->text_size);
    kept->text_size = size;
}

void marks_forget(void)
{
    kept = NULL;
    is_read_only = true;
}

void marks_load(struct marks *memory)
{
    char path[80];
    uint32_t size = present_size();

    kept = memory;
    book_data_path(path, sizeof(path), "mrk");
    is_read_only = storage_is_unreadable(path) || (size && book_is_cut());
    if (!storage_load(path, kept, sizeof(*kept)) || kept->version != MARKS_VERSION
        || kept->count > MARKS_MAX || !kept->text_size != !size)
    {
        rb->memset(kept, 0, sizeof(*kept));
        kept->version = MARKS_VERSION;
        kept->text_size = size;
    }
    if (kept->text_size != size && !is_read_only)
    {
        move_along(size);
        save();
    }
    for (int i = 0; i < MARKS_MAX; i++)
        kept->marks[i].text[MARK_TEXT_SIZE - 1] = '\0';
}

static bool is_before(struct book_place place, struct book_place other)
{
    return place.chapter < other.chapter
        || (place.chapter == other.chapter && place.offset < other.offset);
}

int marks_on_page(void)
{
    const struct layout_page *page = book_page();
    uint32_t chapter = book_place().chapter;
    struct book_place start = { chapter, page->start }, end = { chapter, page->next };

    for (int i = 0; i < marks_count(); i++)
        if (!is_before(kept->marks[i].place, start) && is_before(kept->marks[i].place, end))
            return i;
    return -1;
}

static void insert(int index, const struct mark *mark)
{
    for (int i = kept->count++; i > index; i--)
        kept->marks[i] = kept->marks[i - 1];
    kept->marks[index] = *mark;
}

enum marks_result marks_add(void)
{
    struct mark mark = { .place = { book_place().chapter, book_page()->start },
                         .progress = book_progress() };
    int index = 0;

    if (is_read_only)
        return MARKS_NOT_SAVED;
    if (kept->count == MARKS_MAX)
        return MARKS_FULL;
    book_page_text(mark.text, sizeof(mark.text));
    while ((uint32_t)index < kept->count && is_before(kept->marks[index].place, mark.place))
        index++;
    insert(index, &mark);
    return save() ? MARKS_OK : MARKS_NOT_SAVED;
}

enum marks_result marks_remove(int index)
{
    if (is_read_only)
        return MARKS_NOT_SAVED;
    kept->count--;
    for (uint32_t i = index; i < kept->count; i++)
        kept->marks[i] = kept->marks[i + 1];
    return save() ? MARKS_OK : MARKS_NOT_SAVED;
}
