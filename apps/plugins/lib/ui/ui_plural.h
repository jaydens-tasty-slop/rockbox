/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which form of a word goes with a number: "1 lap", "2 laps". Languages have
 * up to five; the rules are those of Unicode's CLDR for whole numbers. */
#ifndef PLUGIN_UI_PLURAL_H
#define PLUGIN_UI_PLURAL_H

/* In the order of @RULES in tools/plugin_texts.pl */
enum plural_rule {
    PLURAL_ONE_OTHER,           /* English, German, Spanish... */
    PLURAL_OTHER,               /* one form for all: Chinese, Japanese... */
    PLURAL_ONE_UNTIL_1,         /* 0 too: French, Hindi... */
    PLURAL_EAST_SLAVIC,         /* Russian, Ukrainian, Serbian, Croatian */
    PLURAL_POLISH,
    PLURAL_CZECH,               /* and Slovak */
    PLURAL_SLOVENIAN,
    PLURAL_LITHUANIAN,
    PLURAL_LATVIAN,             /* MANY is the form of 0, 10, 11... */
    PLURAL_ROMANIAN,
    PLURAL_ARABIC,
    PLURAL_HEBREW,
    PLURAL_ICELANDIC,
    PLURAL_TAGALOG,
    PLURAL_RULES
};

/* In the order of the ids: ui_plural() adds it to the first */
enum plural_form { FORM_ONE, FORM_TWO, FORM_FEW, FORM_MANY, FORM_OTHER };

enum plural_form plural_form(enum plural_rule rule, unsigned number);

#endif
