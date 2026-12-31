/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdbool.h>
#include <stdint.h>
#include "ui_linebreak.h"
#include "ui_utf8.h"

/* The Chinese and Japanese ones, but not Korean, which has spaces */
#define FIRST_CJK       0x3000          /* their punctuation, and kana */
#define LAST_CJK        0x9fff
#define FIRST_WIDE      0xff00          /* wide forms of ASCII */
#define LAST_WIDE       0xffef

/* Must not start a line. The first row is for beside an ideograph. */
static const uint16_t closing[] = {
    '!', '%', ')', ',', '.', ':', ';', '?', ']', '}',
    0x00b0, 0x2019, 0x201d, 0x2026,             /* degree, quotes, ellipsis */
    0x3001, 0x3002, 0x3005, 0x3009, 0x300b, 0x300d, 0x300f, 0x3011, 0x3015,
    0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087,
    0x30a1, 0x30a3, 0x30a5, 0x30a7, 0x30a9, 0x30c3, 0x30e3, 0x30e5, 0x30e7,
    0x30fb, 0x30fc,                             /* middle dot, long vowel */
    0xff01, 0xff05, 0xff09, 0xff0c, 0xff0e, 0xff1a, 0xff1b, 0xff1f, 0xff5e,
};

/* Must not end one */
static const uint16_t opening[] = {
    '(', '[', '{', 0x2018, 0x201c, 0x3008, 0x300a, 0x300c, 0x300e, 0x3010,
    0x3014, 0xff08,
};

static bool is_one_of(unsigned character, const uint16_t *list, int count)
{
    for (int i = 0; i < count; i++)
        if (list[i] == character)
            return true;
    return false;
}
#define IS_ONE_OF(character, list) \
    is_one_of(character, list, sizeof(list) / sizeof(list[0]))

static bool is_cjk(unsigned character)
{
    return (character >= FIRST_CJK && character <= LAST_CJK) ||
           (character >= FIRST_WIDE && character <= LAST_WIDE);
}

static bool may_break(unsigned before, unsigned after)
{
    return (is_cjk(before) || is_cjk(after)) && !IS_ONE_OF(after, closing) &&
           !IS_ONE_OF(before, opening);
}

int ui_line_break(const char *text, int fits)
{
    if (text[fits] == ' ')
        return fits;
    for (int end = fits; end > 0; ) {
        int previous = end - 1;

        if (text[previous] == ' ')
            return previous;
        while (previous > 0 && ui_utf8_is_inside(text + previous))
            previous--;
        if (may_break(ui_utf8_at(text + previous), ui_utf8_at(text + end)))
            return end;
        end = previous;
    }
    return fits;
}
