/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stddef.h>
#include "calculator.h"
#include "maths.h"
#include "number.h"

/* The value is kept while the expression can't be worked out: after "12+" it
 * is still 12 */
static void update_shown(struct calculator *calculator)
{
    struct calc_result result = evaluate(calculator->editor.tokens,
                                         &calculator->values);

    if (result.error == CALC_OK)
        calculator->shown = result.value;
    else if (result.error == CALC_EMPTY)
        calculator->shown = 0;
}

void calculator_reset(struct calculator *calculator)
{
    *calculator = (struct calculator){ .values.degrees = true };
}

/* ---- = ---- */

/* Pressed again: do the last operation once more, 5+3 = = is 11 */
static void repeat_last_operation(struct calculator *calculator)
{
    char operation[EDITOR_MAX_TOKENS + 1];
    struct editor *editor = &calculator->editor;
    int start;

    editor->cursor = editor->length;
    start = editor_number_start(editor) - 1;
    if (start <= 0 || start == editor->length - 1 ||
        token_kind(editor->tokens[start]) != KIND_BINARY)
        return;

    for (int i = start; i <= editor->length; i++)
        operation[i - start] = editor->tokens[i];
    editor_set_number(editor, calculator->values.answer, operation[0]);
    for (const char *token = operation; *token; token++)
        editor_type(editor, *token);
}

static void close_brackets(struct editor *editor, int count)
{
    editor->cursor = editor->length;
    while (count-- > 0)
        editor_type(editor, ')');
}

void calculator_close_brackets(struct calculator *calculator)
{
    close_brackets(&calculator->editor,
                   evaluate(calculator->editor.tokens,
                            &calculator->values).open_brackets);
}

static bool press_equals(struct calculator *calculator,
                         struct history *history)
{
    struct editor *editor = &calculator->editor;
    struct calc_result result;

    if (calculator->answered)
        repeat_last_operation(calculator);
    result = evaluate(editor->tokens, &calculator->values);
    if (result.error == CALC_EMPTY)
        return false;
    calculator->error = result.error;
    if (result.error) {
        calculator->answered = false;
        editor->cursor = result.position < editor->length
                         ? result.position + 1 : editor->length;
        return true;
    }

    bool worth_keeping = !calculator_is_number(calculator);
    close_brackets(editor, result.open_brackets);
    calculator->answered = true;
    calculator->shown = calculator->values.answer = result.value;
    if (result.store_to >= 0)
        calculator->values.variables[result.store_to] = result.value;
    if (history && worth_keeping)
        history_add(history, editor->tokens, result.value);
    return true;
}

/* ---- typing ---- */

/* After an answer: an operator goes on with it, anything else starts anew */
static void leave_answer(struct calculator *calculator, int next)
{
    enum token_kind kind = next < 128 ? token_kind(next) : KIND_END;
    bool goes_on = kind == KIND_BINARY || kind == KIND_POSTFIX ||
                   kind == KIND_STORE || next == KEY_SIGN;

    if (!calculator->answered)
        return;
    calculator->answered = false;
    if (goes_on)
        editor_set_number(&calculator->editor, calculator->values.answer,
                          next == KEY_SIGN ? '+' : next);
    else
        editor_clear(&calculator->editor);
}

static bool after_number(const struct editor *editor)
{
    return editor_number_start(editor) < editor->cursor;
}

static bool type_tokens(struct editor *editor, const char *tokens)
{
    for (; *tokens; tokens++)
        if (!editor_type(editor, *tokens))
            return false;
    return true;
}

/* A power of 10 or e: 5 and then 10^ is no 510^ */
static bool type_power(struct editor *editor, const char *tokens)
{
    if (after_number(editor))
        editor_type(editor, '*');
    return type_tokens(editor, tokens);
}

void calculator_insert_number(struct calculator *calculator, double number)
{
    struct editor *editor = &calculator->editor, digits;
    bool brackets;

    leave_answer(calculator, KEY_NONE);
    calculator->error = CALC_OK;
    while (after_number(editor))
        editor_backspace(editor);
    editor_set_number(&digits, number, '+');
    brackets = number < 0 && editor->cursor > 0;
    if (brackets)
        editor_type(editor, '(');
    for (int i = 0; i < digits.length; i++)
        editor_type(editor, digits.tokens[i]);
    if (brackets)
        editor_type(editor, ')');
    update_shown(calculator);
}

void calculator_edit(struct calculator *calculator, const char *tokens)
{
    editor_set(&calculator->editor, tokens);
    calculator->answered = false;
    calculator->error = CALC_OK;
    update_shown(calculator);
}

bool calculator_move_cursor(struct calculator *calculator, int steps)
{
    /* the answer's expression can be changed: that is what this is for */
    bool changed = calculator->answered || calculator->error;

    calculator->answered = false;
    calculator->error = CALC_OK;
    return editor_move(&calculator->editor, steps) || changed;
}

/* ---- memory ---- */

static bool press_memory(struct calculator *calculator, int code)
{
    if (code == KEY_MEMORY_CLEAR) {
        calculator->memory = 0;
        return true;
    }
    if (code == KEY_MEMORY_RECALL) {
        calculator_insert_number(calculator, calculator->memory);
        return true;
    }
    /* the number is used up: the next digit starts another */
    if (!calculator->answered)
        press_equals(calculator, NULL);
    if (calculator->error)
        return true;

    double sum = calculator->memory + (code == KEY_MEMORY_ADD
                                       ? calculator->shown
                                       : -calculator->shown);
    if (maths_is_finite(sum))
        calculator->memory = sum;
    else
        calculator->error = CALC_TOO_LARGE;
    return true;
}

/* ---- keys ---- */

static bool press_backspace(struct calculator *calculator)
{
    /* first it only opens the expression again */
    if (calculator->answered) {
        calculator->answered = false;
        return true;
    }
    return editor_backspace(&calculator->editor);
}

static bool type_key(struct calculator *calculator, int code)
{
    struct editor *editor = &calculator->editor;

    if (code != KEY_BACKSPACE)
        leave_answer(calculator, code);
    switch (code) {
    case KEY_CLEAR:
        editor_clear(editor);
        return true;
    case KEY_BACKSPACE:
        return press_backspace(calculator);
    case KEY_SIGN:
        return editor_change_sign(editor);
    case KEY_E_POWER:
        return type_power(editor, (const char[]){ TOKEN_EULER, '^', 0 });
    case KEY_TEN_POWER:
        return type_power(editor, "10^");
    case KEY_KILO:
        return type_tokens(editor, "E3");
    case KEY_MEGA:
        return type_tokens(editor, "E6");
    case KEY_MILLI:
        return type_tokens(editor, "E-3");
    default:
        return editor_type(editor, code);
    }
}

bool calculator_press(struct calculator *calculator, int code,
                      struct history *history)
{
    bool had_error = calculator->error;
    bool changed;

    if (code == KEY_EQUALS)
        return press_equals(calculator, history);
    calculator->error = CALC_OK;
    if (code >= KEY_MEMORY_CLEAR && code <= KEY_MEMORY_SUBTRACT)
        return press_memory(calculator, code);
    if (code == KEY_ANGLE) {
        calculator->values.degrees = !calculator->values.degrees;
        calculator->answered = false;
        changed = true;
    } else
        changed = type_key(calculator, code);
    update_shown(calculator);
    return changed || had_error;
}

/* ---- what to show ---- */

bool calculator_is_number(const struct calculator *calculator)
{
    const char *tokens = calculator->editor.tokens;

    if (tokens[0] == '-')
        tokens++;
    return tokens[token_number_length(tokens)] == TOKEN_END;
}

void calculator_shown_text(const struct calculator *calculator, char *text)
{
    const struct editor *editor = &calculator->editor;
    bool as_typed = !calculator->answered && editor->length > 0 &&
                    calculator_is_number(calculator);

    if (as_typed && editor->length < NUMBER_TEXT_SIZE) {
        for (int i = 0; i <= editor->length; i++)
            text[i] = editor->tokens[i];
    } else
        number_format(text, calculator->shown, NUMBER_SHOWN_DIGITS);
    number_group(text);
}
