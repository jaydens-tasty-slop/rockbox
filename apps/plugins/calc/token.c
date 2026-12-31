/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "token.h"

static const char variable_tokens[VARIABLE_COUNT] = { 'x', 'A', 'B', 'C', 'D' };

int token_variable(char token)
{
    for (int i = 0; i < VARIABLE_COUNT; i++)
        if (variable_tokens[i] == token)
            return i;
    return -1;
}

static bool is_digit(char token)
{
    return token >= '0' && token <= '9';
}

enum token_kind token_kind(char token)
{
    if (is_digit(token) || token == '.' || token == TOKEN_EXPONENT)
        return KIND_NUMBER;
    if (token_variable(token) >= 0)
        return KIND_CONSTANT;
    if (token >= TOKEN_SIN && token <= TOKEN_ABS)
        return KIND_OPEN;
    if (token >= TOKEN_ROOT && token <= TOKEN_PERMUTATIONS)
        return KIND_BINARY;
    if (token >= TOKEN_SQUARED && token <= TOKEN_RECIPROCAL)
        return KIND_POSTFIX;
    if (token >= TOKEN_PI && token <= TOKEN_ANSWER)
        return KIND_CONSTANT;

    switch (token) {
    case TOKEN_END:
        return KIND_END;
    case '(':
        return KIND_OPEN;
    case ')':
        return KIND_CLOSE;
    case '+': case '-': case '*': case '/': case '^':
        return KIND_BINARY;
    case '!': case '%':
        return KIND_POSTFIX;
    case TOKEN_STORE:
        return KIND_STORE;
    default:
        return KIND_UNKNOWN;
    }
}

bool token_wants_value(char token)
{
    enum token_kind kind = token_kind(token);

    return kind == KIND_END || kind == KIND_OPEN || kind == KIND_BINARY;
}

int token_number_length(const char *tokens)
{
    int length = 0;

    while (is_digit(tokens[length]) || tokens[length] == '.')
        length++;
    if (length == 0 || tokens[length] != TOKEN_EXPONENT)
        return length;
    length++;
    if (tokens[length] == '-')
        length++;
    while (is_digit(tokens[length]))
        length++;
    return length;
}
