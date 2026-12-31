/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 the Rockbox developers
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
#include <string.h>
#include "codeclib.h"
#include "ogg_skip.h"

#define HEADER_SIZE 27      /* without the lacing values */
#define CONTINUED   0x01

struct page
{
    off_t pos;
    off_t len;
    off_t next;             /* where the first packet to start here does */
    uint32_t serial;
    uint32_t number;
    bool continued;
    bool ends;              /* a packet ends here */
    bool starts;            /* ...and another starts after it */
};

static uint32_t get_le32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool read_page(off_t pos, struct page *p)
{
    unsigned char h[HEADER_SIZE + 255];

    if (pos >= ci->filesize || !ci->seek_buffer(pos) ||
        ci->read_filebuf(h, HEADER_SIZE) != HEADER_SIZE ||
        memcmp(h, "OggS\0", 5) != 0 ||
        ci->read_filebuf(&h[HEADER_SIZE], h[26]) != h[26])
        return false;

    p->pos = pos;
    p->continued = h[5] & CONTINUED;
    p->serial = get_le32(&h[14]);
    p->number = get_le32(&h[18]);
    p->ends = p->starts = false;
    p->len = p->next = HEADER_SIZE + h[26];
    for (int i = HEADER_SIZE; i < HEADER_SIZE + h[26]; i++)
    {
        p->len += h[i];
        if (p->ends)
            p->starts = true;
        else if (p->continued)
            p->next += h[i];
        if (h[i] < 255)
            p->ends = true;
    }
    return true;
}

/* The page the packet on *first ends on, in *last. Taggers write pages of one
 * size: with leap, steps over ever more of them at a time, and on a miss over
 * half as many. A page with the right number at the right place has only pages
 * of that size before it. */
static bool find_end(const struct page *first, struct page *last, bool leap)
{
    off_t step = 1;

    *last = *first;
    while (!last->ends)
    {
        struct page p;

        /* the first test keeps the offset from overflowing */
        if (step <= (ci->filesize - last->pos) / last->len &&
            read_page(last->pos + step * last->len, &p) &&
            p.serial == last->serial &&
            p.number == last->number + (uint32_t)step && p.continued)
        {
            *last = p;
            if (leap)
                step *= 2;
            else if (step > 1)
                step /= 2;
        }
        else if (step == 1)
            return false;
        else
        {
            leap = false;
            step /= 2;
        }
    }
    return true;
}

bool ogg_skip_packet(off_t page, const char *next)
{
    const off_t back = ci->curpos;
    struct page first, last;

    if (read_page(page, &first) && !first.ends)
    {
        /* A leap can land in the packet after it, if that is as large as a
         * page (a Vorbis setup header): then page by page */
        for (int leap = 2; leap >= 0; leap--)
        {
            char start[7];

            /* first the page where the tag reader saw them end */
            if (leap == 2)
            {
                if (ci->id3->id3v2len <= (unsigned long)page ||
                    !read_page(ci->id3->id3v2len, &last) ||
                    last.serial != first.serial || !last.continued ||
                    !last.ends)
                    continue;
            }
            else if (!find_end(&first, &last, leap))
                continue;
            if (!last.starts && (!read_page(last.pos + last.len, &last) ||
                                 last.continued))
                continue;
            if (next && (!ci->seek_buffer(last.pos + last.next) ||
                         ci->read_filebuf(start, 7) != 7 ||
                         memcmp(start, next, 7) != 0))
                continue;
            if (ci->seek_buffer(last.pos))
                return true;
        }
    }
    ci->seek_buffer(back);
    return false;
}
