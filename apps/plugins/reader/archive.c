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
#include "archive.h"
#include "reader_string.h"

#define END_RECORD_SIZE   22
#define DIRECTORY_SIZE    46
#define LOCAL_SIZE        30
#define METHOD_STORED     0
#define METHOD_DEFLATED   8
#define FLAG_ENCRYPTED    1
#define MAX_CODE_BYTES    4
#define PIECE_SIZE        2048

struct extraction
{
    struct archive *archive;
    uint32_t offset;                /* of the next packed byte */
    uint32_t left;                  /* packed bytes not read yet */
    uint32_t size;                  /* bytes written */
    uint32_t crc;
    bool padded;
    archive_write_function write;
    void *context;
    uint32_t full_size;             /* of the whole entry, unpacked */
};

/* Notes a failure of the card, which isn't one of the book. */
static bool read_at(struct archive *archive, uint32_t offset, void *to, uint32_t size)
{
    if (offset > archive->size || size > archive->size - offset)
        return false;
    bool complete = io_read_at(archive->file, offset, to, size);
    archive->failed |= !complete;
    return complete;
}

static uint32_t get16(const uint8_t *bytes)
{
    return bytes[0] | bytes[1] << 8;
}

static uint32_t get32(const uint8_t *bytes)
{
    return get16(bytes) | get16(bytes + 2) << 16;
}

static bool parse_end_record(struct archive *archive, const uint8_t *record, uint32_t file_size)
{
    if (get32(record) != 0x06054b50)
        return false;
    archive->count = get16(record + 10);
    archive->directory = get32(record + 16);
    return archive->directory < file_size;
}

/* The end record is last, before a comment of up to 64 KB. */
static bool find_end_record(struct archive *archive)
{
    uint8_t buffer[512];
    uint32_t size = archive->size;
    uint32_t lowest = size > 65557 ? size - 65557 : 0;
    uint32_t end = size;

    while (end >= lowest + END_RECORD_SIZE)
    {
        uint32_t start = end > lowest + sizeof(buffer) ? end - sizeof(buffer) : lowest;
        int length = end - start;
        if (!read_at(archive, start, buffer, length))
            return false;
        for (int i = length - END_RECORD_SIZE; i >= 0; i--)
            if (parse_end_record(archive, buffer + i, size))
                return true;
        if (start == lowest)
            return false;
        end = start + END_RECORD_SIZE - 1;
    }
    return false;
}

bool archive_open(struct archive *archive, const char *path)
{
    archive->file = io_open(path);
    archive->failed = archive->file < 0;
    if (archive->failed)
        return false;
    archive->size = io_size(archive->file);
    if (!find_end_record(archive))
    {
        archive_close(archive);
        return false;
    }
    archive_rewind(archive);
    return true;
}

void archive_close(struct archive *archive)
{
    if (archive->file >= 0)
        io_close(archive->file);
    archive->file = -1;
}

bool archive_wake(struct archive *archive, const char *path)
{
    if (archive->file < 0)
        archive->file = io_open(path);
    return archive->file >= 0;
}

void archive_rewind(struct archive *archive)
{
    archive->cursor = archive->directory;
    archive->cursor_index = 0;
}

static void parse_entry(struct archive_entry *entry, const uint8_t *record)
{
    entry->method = get16(record + 8) & FLAG_ENCRYPTED ? 0xffff : get16(record + 10);
    entry->crc = get32(record + 16);
    entry->packed_size = get32(record + 20);
    entry->size = get32(record + 24);
    entry->header = get32(record + 42);
}

static bool read_record(struct archive *archive, uint32_t place, uint8_t *record)
{
    return read_at(archive, place, record, DIRECTORY_SIZE)
        && get32(record) == 0x02014b50;
}

bool archive_entry_at(struct archive *archive, uint32_t place, struct archive_entry *entry)
{
    uint8_t record[DIRECTORY_SIZE];
    if (!read_record(archive, place, record))
        return false;
    parse_entry(entry, record);
    return true;
}

/* A search may take long, so this is also where it can be stopped. */
bool archive_next(struct archive *archive, char *name, uint32_t *place)
{
    uint8_t record[DIRECTORY_SIZE];

    if (archive->cursor_index >= archive->count || !io_go_on(0, 0)
        || !read_record(archive, archive->cursor, record))
        return false;
    int length = get16(record + 28);
    int kept = length < ARCHIVE_NAME_SIZE ? length : 0;
    if (!read_at(archive, archive->cursor + DIRECTORY_SIZE, name, kept))
        return false;
    name[kept] = '\0';
    *place = archive->cursor;
    archive->cursor += DIRECTORY_SIZE + length + get16(record + 30) + get16(record + 32);
    archive->cursor_index++;
    return true;
}

bool archive_find(struct archive *archive, const char *name, struct archive_entry *entry)
{
    char found[ARCHIVE_NAME_SIZE];
    uint32_t place;

    archive_rewind(archive);
    while (archive_next(archive, found, &place))
        if (!strcmp(found, name))
            return archive_entry_at(archive, place, entry);
    return false;
}

static uint32_t read_packed(void *to, uint32_t size, void *context)
{
    struct extraction *extraction = context;
    if (!extraction->left)
    {
        /* inflate looks a few bits past the last code. */
        uint32_t padding = extraction->padded ? 0 : MAX_CODE_BYTES;
        memset(to, 0, padding);
        extraction->padded = true;
        return padding;
    }
    if (size > extraction->left)
        size = extraction->left;
    /* write may use the same file, to look up another entry. */
    if (!read_at(extraction->archive, extraction->offset, to, size))
        return 0;
    extraction->offset += size;
    extraction->left -= size;
    return io_go_on(extraction->size, extraction->full_size) ? size : 0;
}

static uint32_t write_unpacked(const void *data, uint32_t size, void *context)
{
    struct extraction *extraction = context;
    uint32_t room = extraction->full_size - extraction->size;
    uint32_t kept = size < room ? size : room;
    uint32_t piece;

    /* In pieces: a whole window of text takes a quarter of a second. */
    for (uint32_t done = 0; done < kept; done += piece)
    {
        const uint8_t *from = (const uint8_t *)data + done;
        piece = kept - done < PIECE_SIZE ? kept - done : PIECE_SIZE;
        extraction->crc = io_crc(from, piece, extraction->crc);
        extraction->size += piece;
        if (!extraction->write(extraction->context, from, piece)
            || !io_go_on(extraction->size, extraction->full_size))
            return 0;
    }
    return kept == size ? size : 0;
}

static bool copy_stored(struct extraction *extraction, struct inflate_memory *memory)
{
    while (extraction->left)
    {
        uint32_t got = read_packed(memory, INFLATE_INPUT_SIZE, extraction);
        if (!got || !write_unpacked(memory, got, extraction))
            return false;
    }
    return true;
}

bool archive_name(struct archive *archive, const struct archive_entry *entry, char *name)
{
    uint8_t local[LOCAL_SIZE];

    name[0] = '\0';
    if (!read_at(archive, entry->header, local, LOCAL_SIZE))
        return false;
    int length = get16(local + 26);
    if (length >= ARCHIVE_NAME_SIZE || !read_at(archive, entry->header + LOCAL_SIZE, name, length))
        return false;
    name[length] = '\0';
    return true;
}

bool archive_extract(struct archive *archive, const struct archive_entry *entry,
                     struct inflate_memory *memory, archive_write_function write, void *context)
{
    uint8_t local[LOCAL_SIZE];
    struct extraction extraction = {
        .archive = archive, .left = entry->packed_size, .full_size = entry->size,
        .crc = 0xffffffff, .write = write, .context = context };
    bool complete;

    if (entry->size > ARCHIVE_SIZE_LIMIT
        || !read_at(archive, entry->header, local, LOCAL_SIZE)
        || get32(local) != 0x04034b50)
        return false;
    extraction.offset = entry->header + LOCAL_SIZE + get16(local + 26) + get16(local + 28);
    if (entry->method == METHOD_STORED)
        complete = copy_stored(&extraction, memory);
    else if (entry->method == METHOD_DEFLATED)
        complete = !inflate((struct inflate *)memory, INFLATE_RAW, read_packed,
                            &extraction, write_unpacked, &extraction);
    else
        return false;
    return complete && extraction.size == entry->size && ~extraction.crc == entry->crc;
}
