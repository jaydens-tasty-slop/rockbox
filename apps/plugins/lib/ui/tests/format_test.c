/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Values put in texts, the signs in numbers, where lines break, and the plural
 * rules against numbers whose form is known, from the examples of Unicode's
 * CLDR */
#include <stdio.h>
#include <string.h>
#include "plugintexts/ui.h"
#include "ui_linebreak.h"
#include "ui_number_signs.h"
#include "ui_plural.h"
#include "ui_texts.h"

static int failures;

/* ---- ui_format() ---- */

static void check_text(const char *got, const char *wanted)
{
    if (strcmp(got, wanted)) {
        failures++;
        printf("FAILED got \"%s\", wanted \"%s\"\n", got, wanted);
    }
}

static void check_format(void)
{
    char text[64], small[8], one[1];

    ui_format(text, sizeof(text), "{1} of {2}", "3", "9");
    check_text(text, "3 of 9");
    ui_format(text, sizeof(text), "{2}: {1}, {1}", "a", "b");
    check_text(text, "b: a, a");
    ui_format(text, sizeof(text), "{3} {0} {x} { {1", "a", "b");
    check_text(text, "{3} {0} {x} { {1");
    ui_format(text, sizeof(text), "{1}", "{2} %s %n", "never");
    check_text(text, "{2} %s %n");
    ui_format(text, sizeof(text), "", "a");
    check_text(text, "");

    ui_format(small, sizeof(small), "{1}!", "1234567");
    check_text(small, "1234567");
    ui_format(small, sizeof(small), "{1}{2}", "123456789", "0");
    check_text(small, "1234567");
    /* a letter of two bytes that has room for one, and nothing after it */
    ui_format(small, sizeof(small), "123456{1}7", "\xc3\xbc");
    check_text(small, "123456");
    ui_format(small, sizeof(small), "12345{1}7", "\xc3\xbc");
    check_text(small, "12345\xc3\xbc");
    ui_format(one, sizeof(one), "{1}", "a");
    check_text(one, "");
}

/* ---- the signs in a number ---- */

static const char *decimal_sign, *thousands_sign;       /* the language's */

const char *ui_tr(int id)
{
    return id == UI_DECIMAL_SIGN ? decimal_sign : thousands_sign;
}

static void check_number(const char *decimal, const char *thousands,
                         const char *number, const char *wanted)
{
    char text[32];

    decimal_sign = decimal;
    thousands_sign = thousands;
    strcpy(text, number);
    ui_number_signs(text);
    check_text(text, wanted);
}

static void check_numbers(void)
{
    check_number(".", ",", "-1,234,567.89", "-1,234,567.89");
    check_number(",", ".", "-1,234,567.89", "-1.234.567,89");
    check_number(",", " ", "1,234.5E-20", "1 234,5E-20");
    check_number(",", "none", "1,234,567.8", "1234567,8");
    check_number(",", "none", ",", "");
    check_number(",", ".", "", "");
}

/* ---- where lines break ---- */

/* `lines` is the text with a / where a line of at most `width` characters
 * ends; the space there is left out */
static void check_lines(int width, const char *text, const char *lines)
{
    char broken[256] = "";

    while (*text) {
        int fits = 0;

        for (int i = 0; i < width && text[fits]; i++)
            do
                fits++;
            while ((text[fits] & 0xc0) == 0x80);
        if (text[fits])
            fits = ui_line_break(text, fits);
        strncat(broken, text, fits);
        text += fits;
        if (*text == ' ')
            text++;
        if (*text)
            strcat(broken, "/");
    }
    check_text(broken, lines);
}

static void check_line_breaks(void)
{
    check_lines(9, "one two three four", "one two/three/four");
    check_lines(4, "unbreakable a", "unbr/eaka/ble/a");
    check_lines(4, "设置闹钟时间", "设置闹钟/时间");
    check_lines(4, "设置闹钟，时间", "设置闹/钟，时间");
    check_lines(4, "设置闹（时间）", "设置闹/（时间）");
    check_lines(5, "按住 Select 键", "按住/Selec/t 键");
    check_lines(8, "按住Select键退出", "按住Select/键退出");
    check_lines(3, "とめるっと", "とめ/るっと");
    check_lines(4, "한국어 텍스트", "한국어/텍스트");
    check_lines(2, "，，，，", "，，/，，");       /* it has to be somewhere */
}

/* ---- plurals ---- */

#define END -1

struct rule_numbers {
    enum plural_rule rule;
    const char *name;
    int one[12], two[6], few[12], many[12], other[12];
};

static const struct rule_numbers rules[] = {
    { PLURAL_ONE_OTHER, "English", { 1, END }, { END }, { END }, { END },
      { 0, 2, 11, 21, 101, END } },
    { PLURAL_OTHER, "Chinese", { END }, { END }, { END }, { END },
      { 0, 1, 2, 5, 100, END } },
    { PLURAL_ONE_UNTIL_1, "French", { 0, 1, END }, { END }, { END }, { END },
      { 2, 11, 21, 101, END } },
    { PLURAL_EAST_SLAVIC, "Russian", { 1, 21, 31, 101, 1001, END }, { END },
      { 2, 3, 4, 22, 24, 102, END },
      { 0, 5, 10, 11, 12, 14, 19, 20, 111, 112, END }, { END } },
    { PLURAL_POLISH, "Polish", { 1, END }, { END },
      { 2, 3, 4, 22, 24, 102, END },
      { 0, 5, 11, 12, 14, 21, 25, 101, 112, END }, { END } },
    { PLURAL_CZECH, "Czech", { 1, END }, { END }, { 2, 3, 4, END }, { END },
      { 0, 5, 11, 21, 22, 102, END } },
    { PLURAL_SLOVENIAN, "Slovenian", { 1, 101, 201, END }, { 2, 102, END },
      { 3, 4, 103, 104, END }, { END }, { 0, 5, 11, 12, 21, 100, END } },
    { PLURAL_LITHUANIAN, "Lithuanian", { 1, 21, 31, 101, END }, { END },
      { 2, 9, 22, 29, 102, END }, { END },
      { 0, 10, 11, 12, 19, 20, 111, END } },
    { PLURAL_LATVIAN, "Latvian", { 1, 21, 31, 101, END }, { END }, { END },
      { 0, 10, 11, 19, 20, 30, 111, END }, { 2, 9, 22, 29, 102, END } },
    { PLURAL_ROMANIAN, "Romanian", { 1, END }, { END },
      { 0, 2, 16, 19, 101, 119, END }, { END }, { 20, 35, 100, 120, END } },
    { PLURAL_ARABIC, "Arabic", { 1, END }, { 2, END },
      { 3, 10, 103, 110, 1003, END }, { 11, 26, 99, 111, 1011, END },
      { 0, 100, 101, 102, 200, 1000, END } },
    { PLURAL_HEBREW, "Hebrew", { 1, END }, { 2, END }, { END }, { END },
      { 0, 3, 10, 17, 20, 100, END } },
    { PLURAL_ICELANDIC, "Icelandic", { 1, 21, 101, END }, { END }, { END },
      { END }, { 0, 2, 11, 16, 111, END } },
    { PLURAL_TAGALOG, "Tagalog",
      { 0, 1, 2, 3, 5, 7, 8, 10, 13, 100, END }, { END }, { END }, { END },
      { 4, 6, 9, 14, 16, 19, 24, END } },
};

static void check_form(const struct rule_numbers *rule,
                       enum plural_form form, const int *numbers)
{
    for (; *numbers != END; numbers++) {
        enum plural_form got = plural_form(rule->rule, *numbers);
        if (got != form) {
            failures++;
            printf("FAILED %s, %d: form %d, wanted %d\n", rule->name,
                   *numbers, got, form);
        }
    }
}

static void check_plurals(void)
{
    _Static_assert(sizeof(rules) / sizeof(rules[0]) == PLURAL_RULES,
                   "every rule is tested");

    for (int i = 0; i < PLURAL_RULES; i++) {
        check_form(&rules[i], FORM_ONE, rules[i].one);
        check_form(&rules[i], FORM_TWO, rules[i].two);
        check_form(&rules[i], FORM_FEW, rules[i].few);
        check_form(&rules[i], FORM_MANY, rules[i].many);
        check_form(&rules[i], FORM_OTHER, rules[i].other);
    }
}

int main(void)
{
    check_format();
    check_numbers();
    check_line_breaks();
    check_plurals();
    printf("format, numbers, lines and plurals: %d failed\n", failures);
    return failures != 0;
}
