/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A precedence parser with two stacks: values, and the operators and
 * brackets that wait for what comes after them. It works as it reads, and
 * without recursion, because a player's stack is small. */
#include <stddef.h>
#include "evaluate.h"
#include "maths.h"
#include "number.h"

#define MAX_VALUES      24
#define MAX_WAITING     48

/* A sum this much smaller than what went in is only rounding errors:
 * 0.1 + 0.2 - 0.3 */
#define CANCELLED       5e-16

/* Operators with no key of their own */
enum { NEGATE = 'n', TIMES_UNWRITTEN = 'm' };

enum precedence {
    PRECEDENCE_BRACKET,
    PRECEDENCE_SUM, PRECEDENCE_PRODUCT, PRECEDENCE_UNWRITTEN,
    PRECEDENCE_COUNTING, PRECEDENCE_NEGATE, PRECEDENCE_POWER,
};

struct value { double number; bool percent; };
struct waiting { char operator; int position; };

struct parser {
    const char *tokens;
    int position;
    const struct calc_values *given;
    struct value values[MAX_VALUES];
    struct waiting waiting[MAX_WAITING];
    int value_count, waiting_count, open_brackets;
    enum calc_error error;
    int error_position;
};

static void fail(struct parser *parser, enum calc_error error, int position)
{
    if (parser->error)
        return;
    parser->error = error;
    parser->error_position = position;
}

/* ---- the arithmetic ---- */

static double add(double a, double b)
{
    double sum = a + b, largest = maths_abs(a);

    if (maths_abs(b) > largest)
        largest = maths_abs(b);
    return maths_abs(sum) < largest * CANCELLED ? 0 : sum;
}

static enum calc_error divide(double a, double b, double *result)
{
    if (b == 0)
        return CALC_DIVIDE_BY_ZERO;
    *result = a / b;
    return CALC_OK;
}

static enum calc_error modulo(double a, double b, double *result)
{
    if (b == 0)
        return CALC_DIVIDE_BY_ZERO;
    if (maths_abs(a / b) > MATHS_MAX_WHOLE)
        return CALC_TOO_LARGE;
    *result = add(a, -b * maths_floor(maths_snap(a / b)));
    return CALC_OK;
}

static enum calc_error power(double a, double b, double *result)
{
    if (a == 0 && b < 0)
        return CALC_DIVIDE_BY_ZERO;
    if (a < 0 && !maths_is_whole(b))
        return CALC_NOT_REAL;
    *result = maths_power(a, b);
    return CALC_OK;
}

static enum calc_error root(double degree, double x, double *result)
{
    bool odd = maths_is_whole(degree) &&
               maths_floor(degree / 2) * 2 != degree;

    if (degree == 0 || (x == 0 && degree < 0))
        return CALC_DIVIDE_BY_ZERO;
    if (x < 0 && !odd)
        return CALC_NOT_REAL;
    *result = maths_root(degree, x);
    return CALC_OK;
}

static enum calc_error count_choices(double (*count)(double, double),
                                     double n, double k, double *result)
{
    if (!maths_is_whole(n) || !maths_is_whole(k) || k < 0 || n < 0)
        return CALC_WHOLE_ONLY;
    *result = k > n ? 0 : count(n, k);
    return CALC_OK;
}

static enum calc_error calculate_binary(char operator, struct value left,
                                        struct value right, double *result)
{
    double a = left.number, b = right.number;

    switch (operator) {
    case '+':
        *result = add(a, right.percent ? a * b : b);
        return CALC_OK;
    case '-':
        *result = add(a, right.percent ? -a * b : -b);
        return CALC_OK;
    case '*':
    case TIMES_UNWRITTEN:
        *result = a * b;
        return CALC_OK;
    case '/':
        return divide(a, b, result);
    case '^':
        return power(a, b, result);
    case TOKEN_MODULO:
        return modulo(a, b, result);
    case TOKEN_ROOT:
        return root(a, b, result);
    case TOKEN_COMBINATIONS:
        return count_choices(maths_combinations, a, b, result);
    default:
        return count_choices(maths_permutations, a, b, result);
    }
}

static enum calc_error calculate_postfix(char operator, double x,
                                         double *result)
{
    switch (operator) {
    case '%':
        *result = x / 100;
        return CALC_OK;
    case '!':
        if (!maths_is_whole(x) || x < 0)
            return CALC_WHOLE_ONLY;
        if (x > 170)
            return CALC_TOO_LARGE;
        *result = maths_factorial(x);
        return CALC_OK;
    case TOKEN_SQUARED:
        *result = x * x;
        return CALC_OK;
    case TOKEN_CUBED:
        *result = x * x * x;
        return CALC_OK;
    default:
        return divide(1, x, result);
    }
}

static enum calc_error calculate_angle(char function, double angle,
                                       bool degrees, double *result)
{
    if (maths_abs(angle) > MATHS_MAX_ANGLE)
        return CALC_TOO_LARGE;
    double sine = maths_sin(angle, degrees);
    double cosine = maths_cos(angle, degrees);

    if (function == TOKEN_TAN && cosine == 0)
        return CALC_UNDEFINED;
    *result = function == TOKEN_SIN ? sine
            : function == TOKEN_COS ? cosine : maths_snap(sine / cosine);
    return CALC_OK;
}

static enum calc_error calculate_function(char function, double x,
                                          bool degrees, double *result)
{
    switch (function) {
    case TOKEN_SIN:
    case TOKEN_COS:
    case TOKEN_TAN:
        return calculate_angle(function, x, degrees, result);
    case TOKEN_ASIN:
    case TOKEN_ACOS:
        if (maths_abs(x) > 1)
            return CALC_NOT_REAL;
        *result = function == TOKEN_ASIN ? maths_asin(x, degrees)
                                         : maths_acos(x, degrees);
        return CALC_OK;
    case TOKEN_ATAN:
        *result = maths_atan(x, degrees);
        return CALC_OK;
    case TOKEN_LN:
    case TOKEN_LOG:
        if (x <= 0)
            return x == 0 ? CALC_UNDEFINED : CALC_NOT_REAL;
        *result = function == TOKEN_LOG ? maths_log10(x)
                                        : maths_snap(maths_log(x));
        return CALC_OK;
    case TOKEN_SQUARE_ROOT:
        if (x < 0)
            return CALC_NOT_REAL;
        *result = maths_square_root(x);
        return CALC_OK;
    case TOKEN_CUBE_ROOT:
        *result = maths_root(3, x);
        return CALC_OK;
    case TOKEN_ABS:
        *result = maths_abs(x);
        return CALC_OK;
    default:                    /* a bracket */
        *result = x;
        return CALC_OK;
    }
}

/* ---- the stacks ---- */

static void push_value(struct parser *parser, double number)
{
    if (parser->value_count == MAX_VALUES)
        fail(parser, CALC_TOO_DEEP, parser->position);
    else
        parser->values[parser->value_count++] = (struct value){ number, false };
}

static void push_waiting(struct parser *parser, char operator)
{
    if (parser->waiting_count == MAX_WAITING)
        fail(parser, CALC_TOO_DEEP, parser->position);
    else
        parser->waiting[parser->waiting_count++] =
            (struct waiting){ operator, parser->position };
}

/* Replace the last `used` values by a result */
static void replace_values(struct parser *parser, int used, double result,
                           enum calc_error error, int position)
{
    if (!error && !maths_is_finite(result))
        error = CALC_TOO_LARGE;
    if (error)
        fail(parser, error, position);
    parser->value_count -= used - 1;
    parser->values[parser->value_count - 1] = (struct value){ result, false };
}

static enum precedence precedence_of(char operator)
{
    switch (operator) {
    case '+': case '-':
        return PRECEDENCE_SUM;
    case '*': case '/': case TOKEN_MODULO:
        return PRECEDENCE_PRODUCT;
    case TIMES_UNWRITTEN:
        return PRECEDENCE_UNWRITTEN;
    case TOKEN_COMBINATIONS: case TOKEN_PERMUTATIONS:
        return PRECEDENCE_COUNTING;
    case NEGATE:
        return PRECEDENCE_NEGATE;
    case '^': case TOKEN_ROOT:
        return PRECEDENCE_POWER;
    default:
        return PRECEDENCE_BRACKET;
    }
}

/* Work out the operator that has waited least */
static void apply_last(struct parser *parser)
{
    struct waiting last = parser->waiting[--parser->waiting_count];
    struct value *top = &parser->values[parser->value_count - 1];
    double result = 0;
    enum calc_error error;

    if (last.operator == NEGATE) {
        top->number = -top->number;     /* -10% is a percentage still */
        return;
    }
    error = calculate_binary(last.operator, top[-1], top[0], &result);
    replace_values(parser, 2, result, error, last.position);
}

/* Work out what binds tighter than what comes next, back to a bracket */
static void apply_down_to(struct parser *parser, enum precedence next,
                          bool from_the_right)
{
    while (!parser->error && parser->waiting_count > 0) {
        enum precedence last = precedence_of(
            parser->waiting[parser->waiting_count - 1].operator);
        if (last < next || (last == next && from_the_right) ||
            last == PRECEDENCE_BRACKET)
            return;
        apply_last(parser);
    }
}

/* ---- reading: each takes what it reads off the tokens ---- */

static void read_binary(struct parser *parser, char operator)
{
    enum precedence precedence = precedence_of(operator);

    apply_down_to(parser, precedence, precedence == PRECEDENCE_POWER);
    push_waiting(parser, operator);
}

static void read_number(struct parser *parser)
{
    const char *start = parser->tokens + parser->position;
    int length = token_number_length(start);
    double number = 0;

    if (length == 0 || !number_parse(start, length, &number))
        fail(parser, CALC_BAD_NUMBER, parser->position);
    else if (!maths_is_finite(number))
        fail(parser, CALC_TOO_LARGE, parser->position);
    push_value(parser, number);
    parser->position += length - 1;
}

static double constant_value(const struct calc_values *given, char token)
{
    switch (token) {
    case TOKEN_PI:
        return MATHS_PI;
    case TOKEN_EULER:
        return MATHS_E;
    case TOKEN_ANSWER:
        return given->answer;
    default:
        return given->variables[token_variable(token)];
    }
}

/* Where a number, a bracket or a minus may be. Returns whether an operator
 * comes next. */
static bool read_value(struct parser *parser, char token)
{
    switch (token_kind(token)) {
    case KIND_NUMBER:
        read_number(parser);
        return true;
    case KIND_CONSTANT:
        push_value(parser, constant_value(parser->given, token));
        return true;
    case KIND_OPEN:
        push_waiting(parser, token);
        parser->open_brackets++;
        return false;
    case KIND_BINARY:
        if (token == '-')
            push_waiting(parser, NEGATE);
        else
            fail(parser, CALC_MISPLACED, parser->position);
        return false;
    default:
        fail(parser, CALC_MISPLACED, parser->position);
        return false;
    }
}

static void read_postfix(struct parser *parser, char operator)
{
    struct value *top = &parser->values[parser->value_count - 1];
    double result = 0;
    enum calc_error error = calculate_postfix(operator, top->number, &result);

    replace_values(parser, 1, result, error, parser->position);
    top->percent = operator == '%';
}

static void close_bracket(struct parser *parser)
{
    double result = 0;

    apply_down_to(parser, PRECEDENCE_BRACKET, false);
    if (parser->error)
        return;
    if (parser->open_brackets == 0) {
        fail(parser, CALC_MISSING_BRACKET, parser->position);
        return;
    }

    struct waiting bracket = parser->waiting[--parser->waiting_count];
    double inside = parser->values[parser->value_count - 1].number;
    enum calc_error error = calculate_function(
        bracket.operator, inside, parser->given->degrees, &result);
    replace_values(parser, 1, result, error, bracket.position);
    parser->open_brackets--;
}

/* Where an operator may be. Returns whether one comes next again. */
static bool read_operator(struct parser *parser, char token)
{
    switch (token_kind(token)) {
    case KIND_BINARY:
        read_binary(parser, token);
        return false;
    case KIND_POSTFIX:
        read_postfix(parser, token);
        return true;
    case KIND_CLOSE:
        close_bracket(parser);
        return true;
    case KIND_NUMBER:
        if (token_kind(parser->tokens[parser->position - 1]) == KIND_NUMBER) {
            fail(parser, CALC_BAD_NUMBER, parser->position);    /* 5E3.2 */
            return true;
        }
        /* fall through */
    case KIND_CONSTANT:
    case KIND_OPEN:             /* 2pi, 3(4): the token itself is read next */
        read_binary(parser, TIMES_UNWRITTEN);
        parser->position--;
        return false;
    default:
        fail(parser, CALC_MISPLACED, parser->position);
        return true;
    }
}

/* The variable after "store", which must end the expression */
static int read_store(struct parser *parser)
{
    const char *rest = parser->tokens + parser->position;
    int variable = token_variable(rest[1]);

    if (rest[1] == TOKEN_END)
        fail(parser, CALC_INCOMPLETE, parser->position + 1);
    else if (variable < 0 || rest[2] != TOKEN_END)
        fail(parser, CALC_MISPLACED, parser->position + 1);
    return variable;
}

struct calc_result evaluate(const char *tokens,
                            const struct calc_values *values)
{
    /* static: too large for the stack, and nothing here calls back */
    static struct parser parser;
    struct calc_result result = { .store_to = -1 };
    bool operator_next = false;

    parser.tokens = tokens;
    parser.given = values;
    parser.value_count = parser.waiting_count = parser.open_brackets = 0;
    parser.error = CALC_OK;

    for (parser.position = 0; !parser.error; parser.position++) {
        char token = tokens[parser.position];

        if (token == TOKEN_END)
            break;
        if (operator_next && token == TOKEN_STORE) {
            result.store_to = read_store(&parser);
            break;
        }
        operator_next = operator_next ? read_operator(&parser, token)
                                      : read_value(&parser, token);
    }
    if (!operator_next)
        fail(&parser, parser.position == 0 ? CALC_EMPTY : CALC_INCOMPLETE,
             parser.position);

    result.open_brackets = parser.open_brackets;
    while (!parser.error && parser.open_brackets > 0)
        close_bracket(&parser);
    apply_down_to(&parser, PRECEDENCE_BRACKET, false);

    result.error = parser.error;
    if (parser.error) {
        result.position = parser.error_position;
        result.store_to = -1;
    } else
        result.value = parser.values[0].number;
    return result;
}
