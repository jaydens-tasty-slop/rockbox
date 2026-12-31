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
#include "clean_text.h"
#include "reader_io.h"
#include "xml.h"
#include "reader_string.h"
#include "lib/ui/ui_utf8.h"

static uint32_t from_windows_1252(uint8_t byte)
{
    static const uint16_t high[32] = {
        0x20ac, '?', 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030,
        0x160, 0x2039, 0x152, '?', 0x17d, '?', '?', 0x2018, 0x2019, 0x201c, 0x201d,
        0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, '?', 0x17e, 0x178 };
    return byte >= 0x80 && byte < 0xa0 ? high[byte - 0x80] : byte;
}

static int size_from_lead(uint8_t lead)
{
    if (lead < 0x80)
        return 1;
    if (lead < 0xc2 || lead > 0xf4)
        return 0;
    return lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
}

/* Rules out characters written longer than needed, halves of a pair, and
 * numbers past the last character. */
static bool second_fits(uint8_t lead, uint8_t second)
{
    switch (lead)
    {
    case 0xe0: return second >= 0xa0;
    case 0xed: return second < 0xa0;
    case 0xf0: return second >= 0x90;
    case 0xf4: return second < 0x90;
    default:   return true;
    }
}

/* Size of the UTF-8 character at bytes, 0 if it isn't one. It may be more
 * than there are: then the start is right so far. */
static int character_size(const uint8_t *bytes, int count)
{
    int size = size_from_lead(bytes[0]);

    if (size > 1 && count > 1 && !second_fits(bytes[0], bytes[1]))
        return 0;
    for (int i = 1; i < size && i < count; i++)
        if (!ui_utf8_is_inside((const char *)bytes + i))
            return 0;
    return size;
}

static void send_converted(struct text_cleaner *cleaner, uint8_t byte)
{
    char text[4];
    cleaner->send(cleaner->context, text, xml_put_utf8(text, from_windows_1252(byte)));
}

static void drop_held(struct text_cleaner *cleaner, int count)
{
    cleaner->held_size -= count;
    for (int i = 0; i < cleaner->held_size; i++)
        cleaner->held[i] = cleaner->held[i + count];
}

/* Sends what is certain about the held bytes. */
static void settle_held(struct text_cleaner *cleaner)
{
    while (cleaner->held_size)
    {
        int size = character_size(cleaner->held, cleaner->held_size);
        if (size > cleaner->held_size)
            return;
        if (size)
            cleaner->send(cleaner->context, (const char *)cleaner->held, size);
        else
            send_converted(cleaner, cleaner->held[0]);
        drop_held(cleaner, size ? size : 1);
    }
}

void clean_start(struct text_cleaner *cleaner, clean_text_function send, void *context)
{
    cleaner->send = send;
    cleaner->context = context;
    cleaner->held_size = 0;
}

/* Size of the valid text at data, in whole characters. */
static int valid_size(const uint8_t *data, int size)
{
    int valid = 0;
    while (valid < size)
    {
        int length = data[valid] < 0x80 ? 1 : character_size(data + valid, size - valid);
        if (!length || length > size - valid)
            break;
        valid += length;
    }
    return valid;
}

bool clean_is_utf8(const uint8_t *data, int size)
{
    int valid = valid_size(data, size);
    return valid == size || character_size(data + valid, size - valid);
}

void clean_feed(struct text_cleaner *cleaner, const char *data, int size)
{
    while (size > 0)
    {
        int valid = cleaner->held_size ? 0 : valid_size((const uint8_t *)data, size);
        if (valid)
            cleaner->send(cleaner->context, data, valid);
        else
        {
            cleaner->held[cleaner->held_size++] = *data;
            settle_held(cleaner);
            valid = 1;
        }
        data += valid;
        size -= valid;
    }
}

void clean_finish(struct text_cleaner *cleaner)
{
    for (int i = 0; i < cleaner->held_size; i++)
        send_converted(cleaner, cleaner->held[i]);
    cleaner->held_size = 0;
}

void clean_cut_end(char *text)
{
    int length = strlen(text), start = length;

    while (start && ui_utf8_is_inside(text + start - 1))
        start--;
    if (start && size_from_lead(text[start - 1]) > length - start + 1)
        text[start - 1] = '\0';
}
