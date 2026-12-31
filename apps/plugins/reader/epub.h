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
/* Books in epub form (2 and 3). Opening one writes an index to the card; after
 * that a chapter or a contents line is one small read, however big the book. */
#ifndef READER_EPUB_H
#define READER_EPUB_H

#include "xhtml.h"
#include "archive.h"

#define EPUB_TITLE_SIZE        96
#define EPUB_CONTENTS_SIZE     80

enum epub_result
{
    EPUB_OK,
    EPUB_NOT_A_BOOK,                /* no zip file, or nothing to read in it */
    EPUB_PROTECTED,                 /* encrypted by a shop (DRM) */
    EPUB_CARD_ERROR
};

#define EPUB_PATH_SIZE         80

struct epub_header
{
    uint32_t magic;
    uint32_t stamp;                 /* a changed book is indexed again */
    uint32_t chapter_count;
    uint32_t contents_count;
    uint32_t text_size;             /* of all chapters, for the progress */
    char title[EPUB_TITLE_SIZE];
    char author[EPUB_TITLE_SIZE];
};

struct epub_chapter
{
    struct archive_entry entry;
    uint32_t path_hash;
    uint32_t text_before;           /* size of the chapters before this one */
};

struct epub_contents
{
    uint16_t chapter;
    uint16_t depth;
    uint32_t anchor;                /* hash of the id to go to, 0 for the start */
    uint32_t path_hash;             /* of its file, while indexing */
    char title[EPUB_CONTENTS_SIZE];
};

struct epub_work;

struct epub
{
    struct archive archive;
    int index;                      /* the index file; below 0: at rest */
    const char *path;
    char index_path[EPUB_PATH_SIZE];
    struct epub_header header;
};

/* State while a book is indexed. */
struct epub_indexer
{
    struct epub *epub;
    struct epub_work *work;
    int scratch;                    /* the file list and reading order */
    int reference_count;
    int item_count;
    int spine_count;
    char folder[ARCHIVE_NAME_SIZE];     /* of the file being read, with its slash */
    char package_path[ARCHIVE_NAME_SIZE];
    char nav_path[ARCHIVE_NAME_SIZE];   /* epub 3 contents */
    char ncx_path[ARCHIVE_NAME_SIZE];   /* epub 2 contents */
    char *collected;                /* where text goes, NULL for nowhere */
    int collected_size;
    int depth;
    bool in_contents;
    bool failed;
    char href[ARCHIVE_NAME_SIZE];
    struct epub_contents contents;
};

/* What unpacking needs. Only used during a call, so the caller can lend the
 * memory that otherwise holds pages. */
struct epub_work
{
    struct inflate_memory inflate;
    union
    {
        struct xhtml xhtml;         /* for a chapter */
        struct                      /* for the index */
        {
            struct xml xml;
            struct epub_indexer indexer;
        };
    };
};

/* path must stay where it is. stamp is another number when the book's file has
 * changed. index_path and scratch_path are files this may create or replace. */
enum epub_result epub_open(struct epub *epub, const char *path, uint32_t stamp,
                           const char *index_path, const char *scratch_path,
                           struct epub_work *work);
/* Closes the files until something needs them: players allow few open files. */
void epub_rest(struct epub *epub);
void epub_close(struct epub *epub);
bool epub_get_chapter(struct epub *epub, int number, struct epub_chapter *chapter);
/* The chapter in the file that a link names, -1 if there is none. */
int epub_find_chapter(struct epub *epub, uint32_t path_hash);
bool epub_get_contents(struct epub *epub, int number, struct epub_contents *contents);
/* Writes the chapter to flat_path as flat text. A damaged chapter gives the
 * text before the damage. anchor_offset may be NULL. */
enum unpack_result epub_unpack_chapter(struct epub *epub, int number, uint32_t anchor,
                                       const char *flat_path, struct epub_work *work,
                                       uint32_t *anchor_offset);
/* Writes the picture that a link names to a file, whose ending is added to path. */
bool epub_unpack_picture(struct epub *epub, uint32_t path_hash, char *path, size_t size,
                         struct epub_work *work);

#endif
