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
/* Reads entries of a zip file without loading its directory. (The core's zip.h
 * loads all of it, and can't fetch one entry by its name.) */
#ifndef READER_ARCHIVE_H
#define READER_ARCHIVE_H

#include "reader_io.h"
#include "../lib/small_inflate.h"

#define ARCHIVE_NAME_SIZE 256
/* Larger files are refused: a long novel in one file is about 4 MB. */
#define ARCHIVE_SIZE_LIMIT (8 * 1024 * 1024)

/* Returns false to stop. */
typedef bool (*archive_write_function)(void *context, const uint8_t *data, int size);

struct archive
{
    int file;                       /* below 0: at rest */
    uint32_t size;
    bool failed;                    /* the card did, so a list may have been
                                     * cut short without being at its end */
    uint32_t directory;             /* offset of the central directory */
    int count;
    uint32_t cursor;                /* the next directory record */
    int cursor_index;
};

struct archive_entry
{
    uint32_t header;                /* offset of its local header */
    uint32_t packed_size;
    uint32_t size;
    uint32_t crc;
    uint32_t method;
};

bool archive_open(struct archive *archive, const char *path);
void archive_close(struct archive *archive);
/* Opens the file again after archive_close(). */
bool archive_wake(struct archive *archive, const char *path);
/* To go through all entries once: name has room for ARCHIVE_NAME_SIZE, and
 * place finds the entry again. */
void archive_rewind(struct archive *archive);
bool archive_next(struct archive *archive, char *name, uint32_t *place);
bool archive_entry_at(struct archive *archive, uint32_t place, struct archive_entry *entry);
/* The entry's own name; name has room for ARCHIVE_NAME_SIZE. */
bool archive_name(struct archive *archive, const struct archive_entry *entry, char *name);
bool archive_find(struct archive *archive, const char *name, struct archive_entry *entry);
/* Sends the entry's content to write, and never more than the size it claims.
 * False if it is damaged or too large, packed in a way we can't read, or write
 * stopped it. */
bool archive_extract(struct archive *archive, const struct archive_entry *entry,
                     struct inflate_memory *memory, archive_write_function write, void *context);

#endif
