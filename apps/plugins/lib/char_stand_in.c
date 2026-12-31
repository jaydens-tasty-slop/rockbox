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
#include <stdbool.h>
#include <stddef.h>
#include "char_stand_in.h"

struct stand_in
{
    uint16_t character;
    char text[CHAR_STAND_IN_SIZE];
};

/* Sorted. The first are from texts whose Windows-1252 was taken for Latin-1.
 * The player's fallback font has most other signs. */
static const struct stand_in stand_ins[] = {
    { 0x0080, "EUR" }, { 0x0082, "'" }, { 0x0084, "\"" }, { 0x0085, "..." }, { 0x0086, "+" },
    { 0x0087, "++" }, { 0x0089, "%o" }, { 0x008a, "S" }, { 0x008b, "<" }, { 0x008c, "OE" },
    { 0x008e, "Z" }, { 0x0091, "'" }, { 0x0092, "'" }, { 0x0093, "\"" }, { 0x0094, "\"" },
    { 0x0095, "*" }, { 0x0096, "-" }, { 0x0097, "--" }, { 0x0098, "~" }, { 0x0099, "TM" },
    { 0x009a, "s" }, { 0x009b, ">" }, { 0x009c, "oe" }, { 0x009e, "z" }, { 0x009f, "Y" },
    { 0x00a0, " " }, { 0x00a1, "!" }, { 0x00a2, "c" }, { 0x00a3, "GBP" }, { 0x00a5, "Y" },
    { 0x00a6, "|" }, { 0x00a7, "S." }, { 0x00a9, "(c)" }, { 0x00aa, "a" }, { 0x00ab, "<<" },
    { 0x00ac, "-" }, { 0x00ae, "(R)" }, { 0x00b1, "+/-" }, { 0x00b2, "2" }, { 0x00b3, "3" },
    { 0x00b4, "'" }, { 0x00b5, "u" }, { 0x00b6, "P." }, { 0x00b7, "." }, { 0x00b9, "1" },
    { 0x00ba, "o" }, { 0x00bb, ">>" }, { 0x00bc, "1/4" }, { 0x00bd, "1/2" }, { 0x00be, "3/4" },
    { 0x00bf, "?" }, { 0x00c6, "AE" }, { 0x00d0, "D" }, { 0x00d7, "x" }, { 0x00d8, "O" },
    { 0x00de, "Th" }, { 0x00df, "ss" }, { 0x00e6, "ae" }, { 0x00f0, "d" }, { 0x00f7, "/" },
    { 0x00f8, "o" }, { 0x00fe, "th" }, { 0x0110, "D" }, { 0x0111, "d" }, { 0x0126, "H" },
    { 0x0127, "h" }, { 0x0131, "i" }, { 0x0132, "IJ" }, { 0x0133, "ij" }, { 0x0138, "q" },
    { 0x0141, "L" }, { 0x0142, "l" }, { 0x0149, "'n" }, { 0x014a, "N" }, { 0x014b, "n" },
    { 0x0152, "OE" }, { 0x0153, "oe" }, { 0x0166, "T" }, { 0x0167, "t" }, { 0x0237, "j" },
    { 0x1e9e, "SS" }, { 0x2010, "-" }, { 0x2011, "-" }, { 0x2012, "-" }, { 0x2013, "-" },
    { 0x2014, "--" }, { 0x2015, "--" }, { 0x2016, "||" }, { 0x2018, "'" }, { 0x2019, "'" },
    { 0x201a, "'" }, { 0x201b, "'" }, { 0x201c, "\"" }, { 0x201d, "\"" }, { 0x201e, "\"" },
    { 0x201f, "\"" }, { 0x2020, "+" }, { 0x2021, "++" }, { 0x2022, "*" }, { 0x2023, ">" },
    { 0x2024, "." }, { 0x2025, ".." }, { 0x2026, "..." }, { 0x2027, "." }, { 0x2028, " " },
    { 0x2029, " " }, { 0x202f, " " }, { 0x2032, "'" }, { 0x2033, "''" }, { 0x2039, "<" },
    { 0x203a, ">" }, { 0x2043, "-" }, { 0x2044, "/" }, { 0x2053, "~" }, { 0x2090, "a" },
    { 0x2091, "e" }, { 0x2092, "o" }, { 0x2093, "x" }, { 0x2095, "h" }, { 0x2096, "k" },
    { 0x2097, "l" }, { 0x2098, "m" }, { 0x2099, "n" }, { 0x209a, "p" }, { 0x209b, "s" },
    { 0x209c, "t" }, { 0x20ac, "EUR" }, { 0x20b9, "Rs" }, { 0x20bd, "RUB" }, { 0x20bf, "BTC" },
    { 0x2122, "TM" }, { 0x2150, "1/7" }, { 0x2151, "1/9" }, { 0x2152, "1/10" },
    { 0x2189, "0/3" }, { 0x2212, "-" }, { 0x2219, "." }, { 0x25cf, "*" }, { 0x2e3a, "--" },
    { 0x2e3b, "---" }, { 0x3000, " " }, { 0xfb00, "ff" }, { 0xfb01, "fi" }, { 0xfb02, "fl" },
    { 0xfb03, "ffi" }, { 0xfb04, "ffl" },
};

/* The letters below, a space where the table above or nothing has one. */
#define LATIN_START     0x00c0
static const char latin[] =
    "AAAAAA CEEEEIIII NOOOOO  UUUUY  aaaaaa ceeeeiiii nooooo  uuuuy y"
    "AaAaAaCcCcCcCcDd  EeEeEeEeEeGgGgGgGgHh  IiIiIiIiI   JjKk LlLlLl "
    "   NnNnNn   OoOoOo  RrRrRrSsSsSsSsTtTt  UuUuUuUuUuUuWwYyYZzZzZzs";

/* Letters, digits and more of these are written with accents and signs that
 * mean nothing alone. */
static const struct { uint32_t first, last; } left_out[] = {
    { 0x0300, 0x036f }, { 0x0483, 0x0489 }, { 0x061c, 0x061c }, { 0x1ab0, 0x1aff },
    { 0x1dc0, 0x1dff }, { 0x20d0, 0x20ff }, { 0xfe00, 0xfe0f }, { 0xfe20, 0xfe2f },
    { 0xfff9, 0xfffb }, { 0x1f3fb, 0x1f3ff }, { 0xe0000, 0xe01ef },
};

static bool is_left_out(uint32_t character)
{
    for (size_t i = 0; i < sizeof(left_out) / sizeof(*left_out); i++)
        if (character >= left_out[i].first && character <= left_out[i].last)
            return true;
    return false;
}

static const char *find(uint32_t character)
{
    int first = 0, end = sizeof(stand_ins) / sizeof(*stand_ins);

    while (first < end)
    {
        int middle = (first + end) / 2;
        if (stand_ins[middle].character == character)
            return stand_ins[middle].text;
        if (stand_ins[middle].character < character)
            first = middle + 1;
        else
            end = middle;
    }
    return NULL;
}

/* Bold, slanted and other letters for formulas: the alphabet again and again. */
static char formula_letter(uint32_t character)
{
    if (character >= 0x1d7ce && character <= 0x1d7ff)
        return '0' + (character - 0x1d7ce) % 10;
    if (character < 0x1d400 || character > 0x1d6a3)
        return 0;
    int letter = (character - 0x1d400) % 52;
    return letter < 26 ? 'A' + letter : 'a' + letter - 26;
}

static char plain_letter(uint32_t character)
{
    char letter = ' ';

    if (character >= LATIN_START && character < LATIN_START + sizeof(latin) - 1)
        letter = latin[character - LATIN_START];
    else if (character >= 0xff01 && character <= 0xff5e)    /* as wide as Chinese */
        letter = character - 0xff01 + '!';
    else if (character >= 0x2720 && character <= 0x274b)    /* stars and flowers */
        letter = '*';
    else
        return formula_letter(character);
    return letter == ' ' ? 0 : letter;
}

const char *char_stand_in(uint32_t character)
{
    static char letter[2];

    if (character < 0x80 || (character >= 0x3001 && character < 0xfb00))
        return NULL;                /* most of a Chinese book */
    if (character >= 0x2000 && character <= 0x200a)
        return " ";
    letter[0] = plain_letter(character);
    letter[1] = '\0';
    if (letter[0])
        return letter;
    return is_left_out(character) ? "" : find(character);
}
