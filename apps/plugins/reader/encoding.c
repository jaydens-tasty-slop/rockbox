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
#include "encoding.h"
#include "reader_string.h"
#include "xml.h"

/* Those from here on have characters of two bytes. */
#define SHIFT_JIS  10

enum { BY_ITSELF = -1, DOS = -2 };

/* Each one's codepage: enum codepages of rbunicode.h. Files keep the number of
 * the encoding: add only at the end. text_screen.c has their names. */
static const int8_t codepages[ENCODING_COUNT] = {
    [ENCODING_AUTOMATIC] = BY_ITSELF,
    [ENCODING_DOS] = DOS,
    9,                              /* Western */
    8,                              /* Central European */
    7,                              /* the same, ISO */
    3,                              /* Cyrillic */
    1,                              /* Greek */
    6,                              /* Turkish */
    2,                              /* Hebrew */
    5,                              /* Arabic */
    4,                              /* Thai */
    SHIFT_JIS,
    11,                             /* Chinese, simplified */
    13,                             /* Chinese, traditional */
    12,                             /* Korean */
};

/* Code page 437: letters, then lines and blocks for drawings, then signs. */
static uint32_t from_dos(uint8_t byte)
{
    static const uint16_t high[128] = {
        0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7,
        0x00ea, 0x00eb, 0x00e8, 0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5,
        0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9,
        0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192,
        0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba,
        0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb,
        0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
        0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510,
        0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f,
        0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567,
        0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b,
        0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580,
        0x03b1, 0x00df, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4,
        0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6, 0x03b5, 0x2229,
        0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248,
        0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0, 0x00a0 };
    return byte < 0x80 ? byte : high[byte - 0x80];
}

/* How many bytes the character at a lead byte has in a code page. */
static int bytes_of_character(int codepage, uint8_t lead)
{
    bool half_width = codepage == SHIFT_JIS && lead > 0xa0 && lead < 0xe0;
    return lead < 0x80 || codepage < SHIFT_JIS || half_width ? 1 : 2;
}

/* How many of the bytes make up whole characters. */
static int whole_characters(int codepage, const uint8_t *bytes, int count)
{
    int at = 0;
    while (at < count && at + bytes_of_character(codepage, bytes[at]) <= count)
        at += bytes_of_character(codepage, bytes[at]);
    return at;
}

/* No character gets longer than this for each of its bytes. */
#define GROWTH 3

int encoding_decode(int encoding, const uint8_t *from, int *size, bool is_last, char *to, int room)
{
    int codepage = codepages[encoding];
    int count = *size < room / GROWTH ? *size : room / GROWTH;
    char *end = to;

    if (codepage == DOS)
    {
        for (int i = 0; i < count; i++)
            end += xml_put_utf8(end, from_dos(from[i]));
    }
    else
    {
        int whole = whole_characters(codepage, from, count);
        /* Half a character at the very end of the file. */
        count = whole || !is_last ? whole : count;
        end = io_decode(codepage, from, to, count);
    }
    *size = count;
    return end - to;
}

int encoding_of_codepage(int codepage)
{
    int encoding = ENCODING_COUNT - 1;
    while (encoding && codepages[encoding] != codepage)
        encoding--;
    return encoding;
}
