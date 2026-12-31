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
/* Turns a chapter's XHTML into flat text. */
#ifndef READER_XHTML_H
#define READER_XHTML_H

#include "flat_text.h"
#include "archive.h"
#include "xml.h"

#define XHTML_LIST_DEPTH 8

/* Pictures open in the image viewer, where that can come back to the reader. */
#if defined(HAVE_MODERN_IMAGEVIEWER) || defined(READER_HOST_TEST)
#define READER_PICTURES
#endif

/* Books of mathematics keep whole formulas in the descriptions of pictures. */
#define XHTML_DESCRIPTION_SIZE 512

struct xhtml
{
    struct xml xml;
    struct flat_writer writer;
    /* How many of each are open. */
    int skipped;                    /* head, script, style: not text */
    int bold;
    int italic;
    int quotes;
    int preformatted;
    int raised;                     /* sup */
    int lists;
    int16_t item_number[XHTML_LIST_DEPTH];      /* -1 in a bulleted list */
    uint8_t heading;                /* 0, or the level of the open heading */
    enum { NOTE_NONE, NOTE_STARTS, NOTE_OPEN } note;    /* a link to a footnote */
    bool link_is_empty;             /* a link is open, and has no text yet */
    bool cell;                      /* a table cell came before on this row */
    uint32_t wanted_anchor;         /* hash of an id, 0 for none */
    uint32_t anchor_offset;         /* where it was, 0 if it wasn't found */
    char description[XHTML_DESCRIPTION_SIZE];   /* of a picture; or a link's target */
    char path[ARCHIVE_NAME_SIZE];   /* of the chapter in the book, for its links */
};

/* Then the caller sets path. */
void xhtml_start(struct xhtml *xhtml, int file, uint32_t wanted_anchor);
bool xhtml_feed(void *xhtml, const uint8_t *data, int size);
enum unpack_result xhtml_finish(struct xhtml *xhtml, bool complete);

#endif
