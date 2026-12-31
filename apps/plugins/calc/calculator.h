/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the calculator's keys do, and what it shows. No drawing. */
#ifndef CALC_CALCULATOR_H
#define CALC_CALCULATOR_H

#include <stdint.h>
#include "editor.h"
#include "evaluate.h"
#include "history.h"

/* Keys that are not simply a token (token.h); those are below 128 */
enum key_code {
    KEY_NONE = 0,
    KEY_EQUALS = 128, KEY_CLEAR, KEY_BACKSPACE, KEY_SIGN,
    KEY_E_POWER, KEY_TEN_POWER,         /* e^ and 10^ */
    KEY_MEMORY_CLEAR, KEY_MEMORY_RECALL, KEY_MEMORY_ADD, KEY_MEMORY_SUBTRACT,
    KEY_ANGLE,                          /* degrees or radians */
    KEY_KILO, KEY_MEGA, KEY_MILLI,      /* 4.7k: the number times 1000 */
    /* what the function keys do; the screen's, not the calculator's */
    KEY_SECOND, KEY_VARIABLES,
    /* of a calculator with two pages of keys: the other page, the menu */
    KEY_PAGE, KEY_MENU,
};

struct calculator {
    struct editor editor;
    struct calc_values values;
    double memory;
    double shown;               /* what the expression comes to so far */
    bool answered;              /* = was pressed: the next key starts anew or
                                 * goes on with the answer */
    uint8_t error;              /* enum calc_error, from = until a key */
};

void calculator_reset(struct calculator *calculator);
/* false: the key did nothing here. Answers go to the history if there is
 * one (it may be NULL). */
bool calculator_press(struct calculator *calculator, int code,
                      struct history *history);
bool calculator_move_cursor(struct calculator *calculator, int steps);
/* As if typed where the cursor is, in place of a number there */
void calculator_insert_number(struct calculator *calculator, double number);
/* Take an old expression to change it */
void calculator_edit(struct calculator *calculator, const char *tokens);

/* Complete an expression that is to be kept, not worked out */
void calculator_close_brackets(struct calculator *calculator);

/* The expression is one number, or none */
bool calculator_is_number(const struct calculator *calculator);
/* The large line: the number as it is typed, else what the expression comes
 * to, grouped. `text` holds NUMBER_TEXT_SIZE. */
void calculator_shown_text(const struct calculator *calculator, char *text);

#endif
