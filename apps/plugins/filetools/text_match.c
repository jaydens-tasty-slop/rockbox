/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "text_match.h"

/* ---- letters without their accents ---- */

#define LATIN_FIRST 0xC0
#define LATIN_LAST  0x17F

/* What the letters from LATIN_FIRST on become. A capital stands for two
 * letters, see pairs[]; '?' stays as it is. */
static const char latin[LATIN_LAST - LATIN_FIRST + 2] =
    "aaaaaaAceeeeiiii" "dnooooo?ouuuuyTS"       /* C0: capitals */
    "aaaaaaAceeeeiiii" "dnooooo?ouuuuyTy"       /* E0: small */
    "aaaaaaccccccccdd" "ddeeeeeeeeeegggg"       /* 100 */
    "gggghhhhiiiiiiii" "iiJJjjkkklllllll"       /* 120 */
    "lllnnnnnnnnnoooo" "ooOOrrrrrrssssss"       /* 140 */
    "ssttttttuuuuuuuu" "uuuuwwyyyzzzzzzs";      /* 160 */

static const struct { char capital; char letters[3]; } pairs[] = {
    { 'A', "ae" }, { 'O', "oe" }, { 'J', "ij" }, { 'S', "ss" }, { 'T', "th" },
};

/* The letters elsewhere. `shift`: each becomes the one as far from `to` as it
 * is from `first`; otherwise all of them become `to`. */
static const struct { uint16_t first, last, to; bool shift; } ranges[] = {
    { 0x01A0, 0x01A1, 'o', false }, { 0x01AF, 0x01B0, 'u', false },
    { 0x01CD, 0x01CE, 'a', false }, { 0x01CF, 0x01D0, 'i', false },
    { 0x01D1, 0x01D2, 'o', false }, { 0x01D3, 0x01DC, 'u', false },
    { 0x0218, 0x0219, 's', false }, { 0x021A, 0x021B, 't', false },
    /* Greek */
    { 0x0386, 0x0386, 0x03B1, false }, { 0x0388, 0x0388, 0x03B5, false },
    { 0x0389, 0x0389, 0x03B7, false }, { 0x038A, 0x038A, 0x03B9, false },
    { 0x038C, 0x038C, 0x03BF, false }, { 0x038E, 0x038E, 0x03C5, false },
    { 0x038F, 0x038F, 0x03C9, false }, { 0x0391, 0x03A9, 0x03B1, true },
    { 0x03AC, 0x03AC, 0x03B1, false }, { 0x03AD, 0x03AD, 0x03B5, false },
    { 0x03AE, 0x03AE, 0x03B7, false }, { 0x03AF, 0x03AF, 0x03B9, false },
    { 0x03C2, 0x03C2, 0x03C3, false }, { 0x03CA, 0x03CA, 0x03B9, false },
    { 0x03CB, 0x03CB, 0x03C5, false }, { 0x03CC, 0x03CC, 0x03BF, false },
    { 0x03CD, 0x03CD, 0x03C5, false }, { 0x03CE, 0x03CE, 0x03C9, false },
    /* Cyrillic: Io is Ie and short I is I, as they are when a Mac writes them
     * as a letter and an accent */
    { 0x0401, 0x0401, 0x0435, false }, { 0x0451, 0x0451, 0x0435, false },
    { 0x0419, 0x0419, 0x0438, false }, { 0x0439, 0x0439, 0x0438, false },
    { 0x0400, 0x040F, 0x0450, true },  { 0x0410, 0x042F, 0x0430, true },
    /* Arabic: Alef is often typed without its Hamza or Madda */
    { 0x0622, 0x0623, 0x0627, false }, { 0x0625, 0x0625, 0x0627, false },
    /* Vietnamese */
    { 0x1EA0, 0x1EB7, 'a', false }, { 0x1EB8, 0x1EC7, 'e', false },
    { 0x1EC8, 0x1ECB, 'i', false }, { 0x1ECC, 0x1EE3, 'o', false },
    { 0x1EE4, 0x1EF1, 'u', false }, { 0x1EF2, 0x1EF9, 'y', false },
    /* the quotes and dashes that computers make of typed ones */
    { 0x2010, 0x2015, '-', false }, { 0x2018, 0x2019, '\'', false },
    { 0x201C, 0x201D, '"', false },
};

/* An accent written after its letter, as a Mac does */
static bool is_accent(unsigned code)
{
    return code >= 0x300 && code <= 0x36F;
}

static unsigned fold_elsewhere(unsigned code)
{
    for (unsigned i = 0; i < ARRAYLEN(ranges); i++)
        if (code >= ranges[i].first && code <= ranges[i].last)
            return ranges[i].to + (ranges[i].shift ? code - ranges[i].first
                                                   : 0);
    return code;
}

/* Write what a letter becomes, at most 4 bytes; returns the end */
static char *fold_letter(char *out, unsigned code)
{
    if (is_accent(code))
        return out;
    if (code < 0x80) {
        *out++ = code >= 'A' && code <= 'Z' ? code + 'a' - 'A' : code;
        return out;
    }
    char plain = code >= LATIN_FIRST && code <= LATIN_LAST
                 ? latin[code - LATIN_FIRST] : '?';

    if (plain >= 'a') {
        *out++ = plain;
        return out;
    }
    for (unsigned i = 0; i < ARRAYLEN(pairs); i++) {
        if (pairs[i].capital == plain) {
            *out++ = pairs[i].letters[0];
            *out++ = pairs[i].letters[1];
            return out;
        }
    }
    return (char *)rb->utf8encode(fold_elsewhere(code), (unsigned char *)out);
}

void text_fold(char *folded, size_t size, const char *text)
{
    const unsigned char *in = (const unsigned char *)text;
    /* the core's decoder goes past the end of a text that was cut within a
     * letter */
    const unsigned char *end = in + rb->strlen(text);
    const char *last = folded + size - 5;   /* room for a letter and the 0 */

    while (in < end && folded <= last) {
        ucschar_t code;

        in = rb->utf8decode(in, &code);
        folded = fold_letter(folded, code);
    }
    *folded = '\0';
}

/* ---- words ---- */

static bool separates_words(char c)
{
    return c == ' ' || c == '*' || c == '\0';
}

bool query_set(struct text_query *query, const char *typed)
{
    char *out = query->words;

    text_fold(query->words, sizeof(query->words), typed);
    query->count = 0;
    /* close the words up in place */
    for (const char *in = query->words; *in; ) {
        if (separates_words(*in)) {
            in++;
            continue;
        }
        while (!separates_words(*in))
            *out++ = *in++;
        if (*in)
            in++;               /* the 0 may land where it was */
        *out++ = '\0';
        query->count++;
    }
    return query->count > 0;
}

bool query_matches(const struct text_query *query, const char *name)
{
    /* a letter of one byte that is no UTF-8 becomes three */
    static char folded[3 * MAX_PATH + 5];
    const char *word = query->words;

    text_fold(folded, sizeof(folded), name);
    for (int i = 0; i < query->count; i++) {
        if (!rb->strstr(folded, word))
            return false;
        word += rb->strlen(word) + 1;
    }
    return true;
}
