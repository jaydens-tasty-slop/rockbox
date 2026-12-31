/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "editor.h"
#include "number.h"
#include "token.h"

#define MAX_TYPED_DIGITS    NUMBER_KEPT_DIGITS
#define MAX_EXPONENT_DIGITS 3

/* ---- changing the string ---- */

static bool insert_at(struct editor *editor, int position, char token)
{
    if (editor->length == EDITOR_MAX_TOKENS)
        return false;
    for (int i = ++editor->length; i > position; i--)
        editor->tokens[i] = editor->tokens[i - 1];
    editor->tokens[position] = token;
    if (editor->cursor >= position)
        editor->cursor++;
    return true;
}

static bool insert(struct editor *editor, char token)
{
    return insert_at(editor, editor->cursor, token);
}

static void remove_at(struct editor *editor, int position)
{
    for (int i = position; i < editor->length; i++)
        editor->tokens[i] = editor->tokens[i + 1];
    editor->length--;
    if (editor->cursor > position)
        editor->cursor--;
}

void editor_clear(struct editor *editor)
{
    editor->tokens[0] = TOKEN_END;
    editor->length = editor->cursor = 0;
}

bool editor_set(struct editor *editor, const char *tokens)
{
    editor_clear(editor);
    for (; *tokens; tokens++)
        if (!insert(editor, *tokens))
            return false;
    return true;
}

void editor_set_number(struct editor *editor, double number, char next)
{
    char text[NUMBER_TEXT_SIZE];
    bool brackets = number < 0 &&
        (next == '^' || (token_kind(next) == KIND_POSTFIX && next != '%'));

    number_format(text, number, NUMBER_KEPT_DIGITS);
    editor_set(editor, text);
    if (brackets) {
        insert_at(editor, 0, '(');
        insert(editor, ')');
    }
}

/* ---- what is around the cursor ---- */

static char token_before(const struct editor *editor, int position)
{
    return position > 0 ? editor->tokens[position - 1] : TOKEN_END;
}

static int number_start_before(const struct editor *editor, int position)
{
    while (position > 0) {
        char token = token_before(editor, position);
        bool exponent_sign = token == '-' &&
            token_before(editor, position - 1) == TOKEN_EXPONENT;
        if (token_kind(token) != KIND_NUMBER && !exponent_sign)
            break;
        position--;
    }
    return position;
}

int editor_number_start(const struct editor *editor)
{
    return number_start_before(editor, editor->cursor);
}

/* A minus that belongs to the number after it, not between two */
static bool is_sign(const struct editor *editor, int position)
{
    return position >= 0 && editor->tokens[position] == '-' &&
           token_wants_value(token_before(editor, position));
}

struct number_so_far { int digits, exponent_digits; bool point, exponent; };

/* The number the cursor is in or at the end of */
static struct number_so_far number_here(const struct editor *editor)
{
    struct number_so_far number = { 0, 0, false, false };
    const char *token = editor->tokens + editor_number_start(editor);
    int length = token_number_length(token);

    for (; length > 0; length--, token++) {
        if (*token == TOKEN_EXPONENT)
            number.exponent = true;
        else if (*token == '.')
            number.point = true;
        else if (*token != '-' && number.exponent)
            number.exponent_digits++;
        else if (*token != '-')
            number.digits++;
    }
    return number;
}

/* "0" alone gives way to what is typed next */
static void drop_lone_zero(struct editor *editor)
{
    int start = editor_number_start(editor);
    bool lone = start == editor->cursor - 1 && editor->tokens[start] == '0' &&
                token_number_length(editor->tokens + start) == 1;

    if (lone)
        remove_at(editor, start);
}

/* ---- typing ---- */

static bool type_digit(struct editor *editor, char digit)
{
    struct number_so_far number = number_here(editor);

    if (number.exponent ? number.exponent_digits >= MAX_EXPONENT_DIGITS
                        : number.digits >= MAX_TYPED_DIGITS)
        return false;
    drop_lone_zero(editor);
    return insert(editor, digit);
}

static bool type_point(struct editor *editor)
{
    struct number_so_far number = number_here(editor);

    if (number.point || number.exponent)
        return false;
    if (number.digits == 0)
        insert(editor, '0');
    return insert(editor, '.');
}

static bool type_exponent(struct editor *editor)
{
    struct number_so_far number = number_here(editor);

    if (number.exponent)
        return false;
    if (number.digits == 0)
        insert(editor, '1');
    return insert(editor, TOKEN_EXPONENT);
}

static bool type_minus(struct editor *editor)
{
    char before = token_before(editor, editor->cursor);

    if (is_sign(editor, editor->cursor - 1))
        return false;
    if (before == '+' || before == '-')
        remove_at(editor, editor->cursor - 1);
    return insert(editor, '-');         /* a sign, or an exponent's */
}

static bool type_binary(struct editor *editor, char operator)
{
    bool replaced = false;
    char before;

    while (token_kind(token_before(editor, editor->cursor)) == KIND_BINARY) {
        remove_at(editor, editor->cursor - 1);
        replaced = true;
    }
    before = token_before(editor, editor->cursor);
    if (before == TOKEN_EXPONENT || token_kind(before) == KIND_OPEN)
        return replaced;
    if (before == TOKEN_END)
        insert(editor, '0');
    return insert(editor, operator);
}

bool editor_type(struct editor *editor, char token)
{
    bool wants_value =
        token_wants_value(token_before(editor, editor->cursor));

    switch (token_kind(token)) {
    case KIND_NUMBER:
        return token == '.' ? type_point(editor)
             : token == TOKEN_EXPONENT ? type_exponent(editor)
             : type_digit(editor, token);
    case KIND_BINARY:
        return token == '-' ? type_minus(editor)
                            : type_binary(editor, token);
    case KIND_CONSTANT:
    case KIND_OPEN:
        drop_lone_zero(editor);
        return insert(editor, token);
    case KIND_POSTFIX:
    case KIND_CLOSE:
    case KIND_STORE:
        return !wants_value && insert(editor, token);
    default:
        return false;
    }
}

bool editor_backspace(struct editor *editor)
{
    if (editor->cursor == 0)
        return false;
    remove_at(editor, editor->cursor - 1);
    return true;
}

bool editor_move(struct editor *editor, int steps)
{
    int to = editor->cursor + steps;

    if (to < 0 || to > editor->length)
        return false;
    editor->cursor = to;
    return true;
}

bool editor_change_sign(struct editor *editor)
{
    int end = editor->cursor, start;

    while (token_kind(token_before(editor, end)) == KIND_POSTFIX)
        end--;
    start = number_start_before(editor, end);
    if (is_sign(editor, start - 1)) {
        remove_at(editor, start - 1);
        return true;
    }
    if (start == end && !token_wants_value(token_before(editor, end)))
        return false;                   /* after a bracket */
    return insert_at(editor, start, '-');
}
