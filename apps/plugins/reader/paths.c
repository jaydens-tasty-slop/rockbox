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
#include "paths.h"
#include "archive.h"
#include "reader_string.h"

uint32_t text_hash(const char *text)
{
    uint32_t hash = 2166136261u;
    while (*text)
        hash = (hash ^ (uint8_t)*text++) * 16777619u;
    return hash ? hash : 1;
}

void copy_text(char *to, const char *from, size_t size)
{
    size_t length = strlen(from);
    if (length >= size)
        length = size - 1;
    memcpy(to, from, length);
    to[length] = '\0';
}

static int hex_digit(char digit)
{
    if (digit >= '0' && digit <= '9')
        return digit - '0';
    digit |= 0x20;
    return digit >= 'a' && digit <= 'f' ? digit - 'a' + 10 : -1;
}

void decode_percent(char *text)
{
    char *to = text;
    while (*text)
    {
        int high = *text == '%' ? hex_digit(text[1]) : -1;
        int low = high >= 0 ? hex_digit(text[2]) : -1;
        if (low >= 0)
        {
            *to++ = high << 4 | low;
            text += 3;
        }
        else
            *to++ = *text++;
    }
    *to = '\0';
}

void resolve_path(char *path, size_t size, const char *folder, const char *link)
{
    size_t length = 0;

    path[0] = '\0';
    if (link[0] == '/')
        link++;
    else
    {
        copy_text(path, folder, size);
        length = strlen(path);
    }
    while (*link)
    {
        const char *slash = strchr(link, '/');
        size_t part = slash ? (size_t)(slash - link) : strlen(link);
        bool more = slash != NULL;
        if (part == 2 && !memcmp(link, "..", 2))
        {
            if (length)
                length--;
            while (length && path[length - 1] != '/')
                length--;
        }
        else if (!(part == 1 && *link == '.') && length + part + 2 < size)
        {
            memcpy(path + length, link, part);
            length += part;
            if (more)
                path[length++] = '/';
        }
        link += part + more;
    }
    path[length] = '\0';
}

struct flat_link link_target(const char *file, char *href)
{
    char folder[ARCHIVE_NAME_SIZE], path[ARCHIVE_NAME_SIZE];
    char *anchor = strchr(href, '#');

    if (anchor)
        *anchor++ = '\0';
    if (!href[0])                   /* only an id: in the same file */
        copy_text(path, file, sizeof(path));
    else
    {
        copy_text(folder, file, sizeof(folder));
        char *slash = strrchr(folder, '/');
        folder[slash ? slash + 1 - folder : 0] = '\0';
        decode_percent(href);
        resolve_path(path, sizeof(path), folder, href);
    }
    if (anchor)
        decode_percent(anchor);
    return (struct flat_link){ text_hash(path), anchor && *anchor ? text_hash(anchor) : 0 };
}
