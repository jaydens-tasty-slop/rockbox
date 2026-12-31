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
#include "reader_storage.h"
#include "fonts.h"
#include "reader_io.h"
#include "lib/ui/ui_files.h"

#define SETTINGS_FILE     READER_DATA_DIR "/settings"
#define RECENT_FILE       READER_DATA_DIR "/recent"
#define SETTINGS_VERSION  2

struct reader_settings reader_settings;

bool storage_load(const char *path, void *data, size_t size)
{
    if (ui_file_try_recover(path) == UI_FILE_INCOMPLETE)
        return false;
    int file = rb->open(path, O_RDONLY);
    if (file < 0)
        return false;
    bool complete = rb->ffilesize(file) == (off_t)size
        && rb->read(file, data, size) == (ssize_t)size;
    rb->close(file);
    return complete;
}

bool storage_is_unreadable(const char *path)
{
    char byte;
    if (!ui_file_recover(path))
        return true;
    int file = rb->open(path, O_RDONLY);
    if (file < 0)
        return rb->file_exists(path);
    bool failed = rb->read(file, &byte, 1) < 0;
    rb->close(file);
    return failed;
}

/* Half saved can still become the old file or the new one: a second try tells. */
bool storage_save(const char *path, const void *data, size_t size)
{
    enum ui_file_result result = ui_file_save(path, data, size);
    if (result == UI_FILE_HALF_SAVED)
        result = ui_file_save(path, data, size);
    return result == UI_FILE_SAVED;
}

bool storage_write(const char *path, const void *data, size_t size)
{
    int file = io_create(path);
    if (file < 0)
        return false;
    bool complete = rb->write(file, data, size) == (ssize_t)size;
    rb->close(file);
    return complete;
}

static bool is_family(int family)
{
    return family >= 0 && family < fonts_family_count();
}

static bool settings_are_valid(const struct reader_settings *settings)
{
    return settings->version == SETTINGS_VERSION
        && is_family(settings->fonts[0].family) && is_family(settings->fonts[1].family)
        && settings->words_a_minute >= SLOWEST_WORDS && settings->words_a_minute <= FASTEST_WORDS
        && settings->spacing >= 0 && settings->spacing < SPACING_COUNT;
}

/* Files of before there was the last one. It is 0 then. */
static bool load_older(void)
{
    return storage_load(SETTINGS_FILE, &reader_settings,
                        offsetof(struct reader_settings, display_goes_off));
}

void reader_settings_load(void)
{
    rb->mkdir(PLUGIN_APPS_DATA_DIR);
    rb->mkdir(READER_DATA_DIR);
    if (!(storage_load(SETTINGS_FILE, &reader_settings, sizeof(reader_settings)) || load_older())
        || !settings_are_valid(&reader_settings))
        reader_settings = (struct reader_settings){
            .version = SETTINGS_VERSION, .spacing = SPACING_NORMAL, .words_a_minute = 250,
            .fonts[1] = { FONTS_FIXED, LCD_WIDTH < 176 ? 8 : 10 } };
}

void reader_settings_save(void)
{
    storage_save(SETTINGS_FILE, &reader_settings, sizeof(reader_settings));
}

/* ---- Recent books: a number for the version, then records, the last read first --- */

#define RECENT_MAGIC  0x31434552

static off_t record_offset(int index)
{
    return sizeof(uint32_t) + index * sizeof(struct recent_book);
}

/* The list and its length, which is 0 for one of another version, and below 0
 * if the card fails. */
static int open_recent(int flags, int *count)
{
    uint32_t magic = 0;
    int file = rb->open(RECENT_FILE, flags);

    *count = file < 0 || rb->read(file, &magic, sizeof(magic)) < 0 ? -1 : 0;
    if (magic == RECENT_MAGIC)
        *count = MIN((rb->ffilesize(file) - record_offset(0)) / (int)sizeof(struct recent_book),
                     RECENT_BOOKS);
    return file;
}

static bool read_record(int file, int index, struct recent_book *book)
{
    if (rb->lseek(file, record_offset(index), SEEK_SET) != record_offset(index)
        || rb->read(file, book, sizeof(*book)) != sizeof(*book))
        return false;
    book->path[MAX_PATH - 1] = '\0';
    book->title[RECENT_TITLE_SIZE - 1] = '\0';
    return true;
}

int recent_count(void)
{
    int count, file = -1;
    if (ui_file_try_recover(RECENT_FILE) != UI_FILE_INCOMPLETE)
        file = open_recent(O_RDONLY, &count);
    if (file < 0)
        return 0;
    rb->close(file);
    return MAX(0, count);
}

bool recent_get(int index, struct recent_book *book)
{
    int count, file = open_recent(O_RDONLY, &count);
    if (file < 0)
        return false;
    bool found = index < count && read_record(file, index, book);
    rb->close(file);
    return found;
}

static bool write_to_list(struct ui_file_print *list, const void *data, size_t size)
{
    ui_file_add(list, data, size);
    return ui_file_write(data, size);
}

/* Saves the list again: with `first` before the others, unless it is NULL, and
 * without the book at `path`. */
static bool save_recent(const struct recent_book *first, const char *path,
                        struct recent_book *room)
{
    static const uint32_t magic = RECENT_MAGIC;
    struct ui_file_print list = UI_FILE_EMPTY;
    int count, written = 0;

    if (!ui_file_recover(RECENT_FILE) || !ui_file_begin(RECENT_FILE))
        return false;
    bool complete = write_to_list(&list, &magic, sizeof(magic));
    if (first)
    {
        complete = complete && write_to_list(&list, first, sizeof(*first));
        written++;
    }
    int file = open_recent(O_RDONLY, &count);   /* it is there by now, if empty */
    complete = complete && count >= 0;
    for (int i = 0; complete && i < count && written < RECENT_BOOKS; i++)
    {
        complete = read_record(file, i, room);
        if (!complete || !rb->strcmp(room->path, path))
            continue;
        complete = write_to_list(&list, room, sizeof(*room));
        written++;
    }
    if (file >= 0)
        rb->close(file);
    enum ui_file_result result = ui_file_finish(complete);
    /* Half saved: it can still become the old list or this one. This one isn't
     * made again, for what is read now may be half of it. */
    if (result == UI_FILE_HALF_SAVED)
        return ui_file_recover(RECENT_FILE) && ui_file_holds(RECENT_FILE, list);
    return result == UI_FILE_SAVED;
}

/* For the book that is first already: a few bytes in place, which no power cut
 * can do much harm to. */
static bool save_progress(const struct recent_book *book, struct recent_book *room)
{
    off_t place = record_offset(0) + offsetof(struct recent_book, progress);
    int count, file = ui_file_recover(RECENT_FILE) ? open_recent(O_RDWR, &count) : -1;

    if (file < 0)
        return false;
    bool done = count > 0 && read_record(file, 0, room) && !rb->strcmp(room->path, book->path)
        && !rb->strcmp(room->title, book->title)
        && (room->progress == book->progress
            || (rb->lseek(file, place, SEEK_SET) == place
                && rb->write(file, &book->progress, sizeof(book->progress))
                   == sizeof(book->progress)));
    return rb->close(file) == 0 && done;
}

bool recent_add(const char *path, const char *title, int progress,
                struct recent_book *books)
{
    struct recent_book *book = &books[0], *room = &books[1];

    rb->memset(book, 0, sizeof(*book));
    rb->strlcpy(book->path, path, sizeof(book->path));
    rb->strlcpy(book->title, title, sizeof(book->title));
    book->progress = progress;
    return save_progress(book, room) || save_recent(book, path, room);
}

bool recent_remove(const char *path, struct recent_book *room)
{
    return save_recent(NULL, path, room);
}
