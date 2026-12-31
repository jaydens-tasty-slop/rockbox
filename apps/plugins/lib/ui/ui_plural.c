/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_plural.h"
#include <stdbool.h>

static bool is_between(unsigned number, unsigned low, unsigned high)
{
    return number >= low && number <= high;
}

/* 1, 21, 31... but not 11 */
static bool ends_in_one(unsigned number)
{
    return number % 10 == 1 && number % 100 != 11;
}

/* 2 to 4, 22 to 24... but not 12 to 14 */
static bool ends_in_two_to_four(unsigned number)
{
    return is_between(number % 10, 2, 4) && !is_between(number % 100, 12, 14);
}

static bool is_in_teens(unsigned number)
{
    return is_between(number % 100, 11, 19);
}

static enum plural_form slovenian(unsigned number)
{
    switch (number % 100) {
    case 1:
        return FORM_ONE;
    case 2:
        return FORM_TWO;
    case 3:
    case 4:
        return FORM_FEW;
    default:
        return FORM_OTHER;
    }
}

static enum plural_form lithuanian(unsigned number)
{
    if (is_in_teens(number) || number % 10 == 0)
        return FORM_OTHER;
    return number % 10 == 1 ? FORM_ONE : FORM_FEW;
}

static enum plural_form latvian(unsigned number)
{
    if (is_in_teens(number) || number % 10 == 0)
        return FORM_MANY;
    return number % 10 == 1 ? FORM_ONE : FORM_OTHER;
}

static enum plural_form romanian(unsigned number)
{
    if (number == 1)
        return FORM_ONE;
    return number == 0 || is_between(number % 100, 1, 19) ? FORM_FEW
                                                          : FORM_OTHER;
}

static enum plural_form arabic(unsigned number)
{
    if (number == 1)
        return FORM_ONE;
    if (number == 2)
        return FORM_TWO;
    if (is_between(number % 100, 3, 10))
        return FORM_FEW;
    return is_between(number % 100, 11, 99) ? FORM_MANY : FORM_OTHER;
}

static enum plural_form tagalog(unsigned number)
{
    unsigned last = number % 10;

    return is_between(number, 1, 3) || (last != 4 && last != 6 && last != 9)
           ? FORM_ONE : FORM_OTHER;
}

enum plural_form plural_form(enum plural_rule rule, unsigned number)
{
    switch (rule) {
    case PLURAL_OTHER:
        return FORM_OTHER;
    case PLURAL_ONE_UNTIL_1:
        return number <= 1 ? FORM_ONE : FORM_OTHER;
    case PLURAL_EAST_SLAVIC:
        return ends_in_one(number) ? FORM_ONE
             : ends_in_two_to_four(number) ? FORM_FEW : FORM_MANY;
    case PLURAL_POLISH:
        return number == 1 ? FORM_ONE
             : ends_in_two_to_four(number) ? FORM_FEW : FORM_MANY;
    case PLURAL_CZECH:
        return number == 1 ? FORM_ONE
             : is_between(number, 2, 4) ? FORM_FEW : FORM_OTHER;
    case PLURAL_SLOVENIAN:
        return slovenian(number);
    case PLURAL_LITHUANIAN:
        return lithuanian(number);
    case PLURAL_LATVIAN:
        return latvian(number);
    case PLURAL_ROMANIAN:
        return romanian(number);
    case PLURAL_ARABIC:
        return arabic(number);
    case PLURAL_HEBREW:
        return number == 1 ? FORM_ONE : number == 2 ? FORM_TWO : FORM_OTHER;
    case PLURAL_ICELANDIC:
        return ends_in_one(number) ? FORM_ONE : FORM_OTHER;
    case PLURAL_TAGALOG:
        return tagalog(number);
    default:
        return number == 1 ? FORM_ONE : FORM_OTHER;
    }
}
