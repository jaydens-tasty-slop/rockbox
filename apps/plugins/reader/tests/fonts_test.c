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
/* The widths that fonts.c keeps, against those of a made-up player, and what
 * is written for the characters that its fonts lack. */
#include "plugin.h"
#include "lib/char_stand_in.h"
#include "fonts.h"
#include "flat_text.h"
#include "reader_io.h"

static struct font fonts[2] = { { .height = 12 }, { .height = 12 } };
static bool has_fallback;
static bool fallback_waits;             /* until a text is measured */
static int reads;

/* Every letter has a width of its own kind: the wide ones 12, but for some. */
static int width_in(int font, uint32_t character)
{
    if (!character)
        return 5;
    if (character >= FONTS_WIDE_START && !has_fallback)
        return 5;                       /* the empty box */
    if (character >= FONTS_WIDE_START)
        return character % 7 ? 12 + font : 6;
    return 3 + character % 9 + font;
}

static int font_get_width(struct font *font, uint32_t character)
{
    reads++;
    return width_in(font - fonts, character);
}

/* What the font draws: the empty box, or a picture of the character. */
static const unsigned char *font_get_bits(struct font *font, uint32_t character)
{
    static unsigned char bits[2 * 16];
    bool is_box = !character || (character >= FONTS_WIDE_START && !has_fallback);

    memset(bits, 0, sizeof(bits));
    for (int i = 0; i < 4; i++)
        bits[i] = is_box ? 0x7e : (character + 0x01010101u * (font - fonts + 1)) >> 8 * i;
    return bits;
}

static int font_measurestring(const unsigned char *text, size_t max_bytes, size_t max_width,
                              int *width, int *height, int font)
{
    (void)text; (void)max_bytes; (void)max_width; (void)width; (void)height; (void)font;
    has_fallback |= fallback_waits;
    return 0;
}

static const unsigned char *utf8decode(const unsigned char *text, uint32_t *character)
{
    int more = *text >= 0xc0;
    *character = more ? (text[0] & 0x1f) << 6 | (text[1] & 0x3f) : *text;
    return text + 1 + more;
}

static struct font *font_get(int id) { return &fonts[id]; }
static int font_load(const char *path) { return strstr(path, "-Bold") ? 1 : 0; }
static void font_unload(int id) { (void)id; }
static bool file_exists(const char *path) { (void)path; return true; }

static const struct plugin_api api = {
    font_get_width, font_get, font_load, font_unload, file_exists, memset, snprintf,
    font_get_bits, font_measurestring, utf8decode
};
const struct plugin_api *rb = &api;

/* With those of a stand-in added up. */
static int wanted_width(uint32_t character, int style)
{
    const char *text = !has_fallback && character >= FONTS_WIDE_START
                     ? char_stand_in(character) : NULL;
    int width = 0;

    if (io_is_mark(character) && !text)
        return 0;
    if (!text)
        return width_in(style ? 1 : 0, character) + fonts_letter_gap(style);
    while (*text)
    {
        uint32_t letter;
        text = (const char *)utf8decode((const unsigned char *)text, &letter);
        width += width_in(style ? 1 : 0, letter) + fonts_letter_gap(style);
    }
    return width;
}

static void compare(const char *when)
{
    struct layout_font font = fonts_for_layout();

    for (int style = 0; style <= FLAT_BOLD; style += FLAT_BOLD)
        for (uint32_t character = ' '; character < 0x10100; character++)
        {
            int wanted = wanted_width(character, style);
            int got = font.character_width(font.context, character, style);
            if (got != wanted)
            {
                printf("%s: %x in style %d is %d wide, not %d\n", when, (unsigned)character, style, got, wanted);
                exit(1);
            }
        }
}

static void expect(uint32_t character, const char *wanted)
{
    const char *text = char_stand_in(character);

    if (text == wanted || (text && wanted && !strcmp(text, wanted)))
        return;
    printf("%x is written \"%s\", not \"%s\"\n", (unsigned)character, text ? text : "(itself)",
           wanted ? wanted : "(itself)");
    exit(1);
}

static void check_stand_ins(void)
{
    static const struct { uint32_t character; const char *text; } wanted[] = {
        { 0x200a, " " }, { 0x2009, " " }, { 0x202f, " " }, { 0xa0, " " }, { 0x3000, " " },
        { 0x201c, "\"" }, { 0x2019, "'" }, { 0x92, "'" }, { 0xab, "<<" }, { 0x203a, ">" },
        { 0x2014, "--" }, { 0x2011, "-" }, { 0x2026, "..." }, { 0x2022, "*" },
        { 0x2727, "*" }, { 0xbd, "1/2" }, { 0xfb03, "ffi" },
        { 0x152, "OE" }, { 0xdf, "ss" }, { 0xe9, "e" }, { 0x17d, "Z" }, { 0x141, "L" },
        { 0xff21, "A" }, { 0x1d400, "A" }, { 0x1d7ff, "9" },
        { 0x301, "" }, { 0x20dd, "" }, { 0xe0101, "" }, { 0xfe0f, "" },
        { 'a', NULL }, { 0x3b1, NULL }, { 0x416, NULL }, { 0x4e00, NULL }, { 0xac00, NULL },
        { 0x5d0, NULL }, { 0x628, NULL }, { 0x1f600, NULL }, { 0xfffd, NULL } };

    for (size_t i = 0; i < ARRAYLEN(wanted); i++)
        expect(wanted[i].character, wanted[i].text);
    for (uint32_t character = 0; character < 0x110000; character++)
    {
        const char *text = char_stand_in(character);
        if (text && strlen(text) > LAYOUT_STAND_IN)
            expect(character, "something shorter");
    }
}

static void check_lacking(void)
{
    struct layout_font font = fonts_for_layout();

    has_fallback = false;
    fonts_check_widths();
    const char *text = font.stand_in(font.context, 0x2026, 0);
    if (!text || strcmp(text, "..."))
    {
        printf("no stand-in for what the font lacks\n");
        exit(1);
    }
    if (font.stand_in(font.context, 0xe9, 0) || font.stand_in(font.context, 0x4e00, 0))
    {
        printf("a stand-in for what the font has, or for Chinese\n");
        exit(1);
    }
    fallback_waits = true;
    fonts_check_widths();
    if (font.stand_in(font.context, 0x2026, 0))
    {
        printf("the player's other font wasn't asked for\n");
        exit(1);
    }
    fallback_waits = false;
}

int main(void)
{
    static struct font_widths memory[2];

    check_stand_ins();
    has_fallback = true;
    fonts_load(FONTS_LARGE, 12);
    compare("nothing kept");
    memset(memory, 0x5a, sizeof(memory));
    fonts_keep_widths(memory);
    compare("first");
    reads = 0;
    compare("again");
    if (reads > 2 * 0x10100 / 4)
    {
        printf("%d widths read again\n", reads);
        return 1;
    }
    fonts_load(FONTS_LARGE, 14);
    compare("another size");
    for (int i = 0; i < 3; i++)
    {
        has_fallback = !has_fallback;
        fonts_check_widths();
        compare(has_fallback ? "the player's other font came" : "the player's other font went");
    }
    check_lacking();
    fonts_keep_widths(NULL);
    compare("nothing kept again");
    return 0;
}
