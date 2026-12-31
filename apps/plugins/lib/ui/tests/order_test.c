/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lines with words of both directions. What the screen shows from left to
 * right is worked out as the core does it: a run of Hebrew is turned round,
 * the rest stays. The capital letters here stand for Hebrew ones. */
#include <stdio.h>
#include "plugin.h"
#include "bidi.h"
#include "ui_order.h"

static int failures;

static size_t length_of(const char *text)
{
    return strlen(text);
}

static size_t copy(char *to, const char *from, size_t size)
{
    snprintf(to, size, "%s", from);
    return strlen(from);
}

static const unsigned char *decode(const unsigned char *text, ucschar_t *c)
{
    if (*text < 0x80) {
        *c = *text;
        return text + 1;
    }
    *c = (text[0] & 0x1f) << 6 | (text[1] & 0x3f);
    return text + 2;
}

static const struct test_api api = {
    .strlen = length_of, .memcpy = memcpy, .strlcpy = copy, .utf8decode = decode,
};
const struct test_api *rb = &api;

/* "A" is alef, U+05D0, and so on */
static void to_hebrew(char *to, const char *from)
{
    for (; *from; from++)
        if (*from >= 'A' && *from <= 'Z') {
            *to++ = '\xd7';
            *to++ = '\x90' + *from - 'A';
        } else
            *to++ = *from;
    *to = '\0';
}

static void from_hebrew(char *to, const char *from)
{
    for (; *from; from++)
        *to++ = *from == '\xd7' ? *++from - '\x90' + 'A' : *from;
    *to = '\0';
}

static void check(const char *text, const char *wanted)
{
    char line[256], got[256];

    to_hebrew(line, text);
    from_hebrew(got, ui_order_from_right(line));
    if (strcmp(got, wanted)) {
        failures++;
        printf("FAILED \"%s\": got \"%s\", wanted \"%s\"\n", text, got, wanted);
    }
}

int main(void)
{
    check("nothing to do, 5", "nothing to do, 5");
    check("", "");
    check("AB CD", "AB CD");
    check("AB 12", "12 AB");
    check("AB 12 CD", "CD 12 AB");
    check("12 AB", "AB 12");
    check("AB 2 km, CD", "CD ,2 km AB");
    check("AB: x^3-2", "x^3-2 :AB");
    check("AB x =", "x = AB");
    check("AB = CD", "CD = AB");
    check("AB 10%", "10% AB");
    check("AB -5 CD", "CD -5 AB");
    check("AB (cd) EF", "EF (cd) AB");
    check("AB 10:47", "10:47 AB");
    check("AB 23/12/2026", "23/12/2026 AB");
    check("'A", "'A");
    check("'A, 5", "5 ,'A");
    check("AB, 'C", "'AB, C");              /* all from the right: AB, C' */
    check("AB 1/(2x). C", "C .1/(2x) AB");
    check("AB sin(x) (C)", "(C) sin(x) AB");
    check("A'B C' 5", "5 'A'B C");    /* drawn left of the C */
    printf("lines from the right: %d failed\n", failures);
    return failures != 0;
}
