/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "mark_label.h"

static bool is_between(uint32_t letter, uint32_t first, uint32_t last)
{
    return letter >= first && letter <= last;
}

static uint32_t capital(uint32_t letter)
{
    if (is_between(letter, 'a', 'z') || is_between(letter, 0xe0, 0xf6) ||
        is_between(letter, 0xf8, 0xfe) ||           /* Latin with accents */
        is_between(letter, 0x3b1, 0x3c1) || is_between(letter, 0x3c3, 0x3c9) ||
        is_between(letter, 0x430, 0x44f))           /* Greek, Cyrillic */
        return letter - 0x20;
    if (is_between(letter, 0x450, 0x45f))
        return letter - 0x50;
    if (is_between(letter, 0x100, 0x137) || is_between(letter, 0x14a, 0x177))
        return letter & ~1u;
    return letter;
}

static bool is_sign(uint32_t letter)
{
    return letter < 'A' || is_between(letter, '[', '`') ||
           is_between(letter, '{', 0xbf) ||
           is_between(letter, 0x2000, 0x2bff) ||    /* dashes, quotes... */
           is_between(letter, 0x3000, 0x303f);
}

uint32_t mark_letter(const char *name)
{
    static const struct { uint16_t first, last, letter; } scripts[] = {
        { 0x3041, 0x30ff, 0x3042 },         /* Japanese kana */
        { 0x3400, 0x9fff, 0x6f22 },         /* Chinese characters */
        { 0xac00, 0xd7a3, 0xd55c },         /* Korean */
    };
    ucschar_t letter;

    rb->utf8decode((const unsigned char *)name, &letter);
    letter = capital(letter);
    if (is_sign(letter))
        return '#';
    for (unsigned i = 0; i < ARRAYLEN(scripts); i++)
        if (is_between(letter, scripts[i].first, scripts[i].last))
            return scripts[i].letter;
    return letter;
}

static const char *next_word(const char *name)
{
    while (*name && *name != ' ')
        name++;
    while (*name == ' ' || *name == '&' || *name == '(' || *name == '-')
        name++;
    return name;
}

void name_initials(const char *name, char *text, size_t size)
{
    unsigned char *end = (unsigned char *)text;
    ucschar_t letter;

    for (int i = 0; i < 2 && *name; i++) {
        rb->utf8decode((const unsigned char *)name, &letter);
        if (end + 5 > (unsigned char *)text + size)
            break;
        end = rb->utf8encode(capital(letter), end);
        name = next_word(name);
    }
    *end = '\0';
}
