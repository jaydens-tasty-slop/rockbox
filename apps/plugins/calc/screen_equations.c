/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The equation helpers: a quadratic, two lines, and any function. */
#include "app.h"
#include "equations.h"
#include "form.h"
#include "label.h"
#include "number.h"

/* ---- a x^2 + b x + c = 0 ---- */

static const struct form_field quadratic_fields[] = {
    { "a", &state.quadratic[0], NULL, 0 },
    { "b", &state.quadratic[1], NULL, 0 },
    { "c", &state.quadratic[2], NULL, 0 },
};

/* "1.5 +/- 2i" */
static void draw_complex(struct rect area, double real, double imaginary)
{
    char first[NUMBER_TEXT_SIZE], second[NUMBER_TEXT_SIZE], both[72];

    number_format(first, real, 6);
    number_format(second, imaginary, 6);
    rb->snprintf(both, sizeof(both), "%s " SIGN_PLUS_MINUS " %si", first,
                 second);
    ui_number_signs(both);
    form_result(&area, "x", both);
    form_message(area, ui_tr(CALC_NO_REAL_ROOTS));
}

static void quadratic_results(struct rect area)
{
    const double *k = state.quadratic;
    double first, second;

    switch (solve_quadratic(k[0], k[1], k[2], &first, &second)) {
    case ROOTS_NONE:
        form_message(area, ui_tr(CALC_NO_X));
        break;
    case ROOTS_ALL:
        form_message(area, ui_tr(CALC_ANY_X));
        break;
    case ROOTS_ONE:
        form_number(&area, "x", first);
        break;
    case ROOTS_TWO:
        form_number(&area, "x1", first);
        form_number(&area, "x2", second);
        break;
    case ROOTS_COMPLEX:
        draw_complex(area, first, second);
        break;
    }
}

static const struct form quadratic_form = {
    .title = CALC_QUADRATIC,
    .formula = "ax" LABEL_RAISE "2" LABEL_RAISE " + bx + c = 0",
    .fields = quadratic_fields, .count = 3, .columns = 3,
    .draw_results = quadratic_results,
};

static void quadratic_draw(void)
{
    form_draw(&quadratic_form);
}

static bool quadratic_event(const struct ui_event *event)
{
    return form_event(&quadratic_form, event);
}

const struct ui_screen quadratic_screen = {
    .name = "quadratic", .draw = quadratic_draw, .event = quadratic_event,
};

/* ---- a x + b y = c, twice ---- */

static const struct form_field pair_fields[] = {
    { "a1", &state.pair[0], NULL, 0 },
    { "b1", &state.pair[1], NULL, 0 },
    { "c1", &state.pair[2], NULL, 0 },
    { "a2", &state.pair[3], NULL, 0 },
    { "b2", &state.pair[4], NULL, 0 },
    { "c2", &state.pair[5], NULL, 0 },
};

static void pair_results(struct rect area)
{
    double x, y;

    switch (solve_pair(&state.pair[0], &state.pair[3], &x, &y)) {
    case ROOTS_NONE:
        form_message(area, ui_tr(CALC_NO_PAIR));
        break;
    case ROOTS_ALL:
        form_message(area, ui_tr(CALC_MANY_PAIRS));
        break;
    default:
        form_number(&area, "x", x);
        form_number(&area, "y", y);
        break;
    }
}

static const struct form pair_form = {
    .title = CALC_TWO_EQUATIONS,
    .formula = "ax + by = c",
    .fields = pair_fields, .count = 6, .columns = 3,
    .draw_results = pair_results,
};

static void pair_draw(void)
{
    form_draw(&pair_form);
}

static bool pair_event(const struct ui_event *event)
{
    return form_event(&pair_form, event);
}

const struct ui_screen pair_screen = {
    .name = "pair", .draw = pair_draw, .event = pair_event,
};

/* ---- any function = 0 ---- */

static const struct form_field solve_fields[] = {
    { "0 =", NULL, state.solve_function, 0 },
    { NULL, &state.solve_start, NULL, CALC_LOOK_NEAR },
};

static enum { NOTHING_TO_SOLVE, SOLVED, NOT_FOUND } outcome;
static double solution;

static bool value_at(double x, double *y)
{
    static struct calc_values values;

    values = state.calculator.values;
    values.variables[VARIABLE_X] = x;
    struct calc_result result = evaluate(state.solve_function, &values);
    *y = result.value;
    return result.error == CALC_OK;
}

/* Takes up to a tenth of a second on a player, so not while drawing */
static void solve(void)
{
    if (state.solve_function[0] == '\0')
        outcome = NOTHING_TO_SOLVE;
    else if (solve_function(value_at, state.solve_start, &solution))
        outcome = SOLVED;
    else
        outcome = NOT_FOUND;
}

static void solve_results(struct rect area)
{
    switch (outcome) {
    case NOTHING_TO_SOLVE:
        form_message(area, ui_tr(CALC_TYPE_FUNCTION));
        break;
    case SOLVED:
        form_number(&area, "x", solution);
        break;
    case NOT_FOUND:
        form_message(area, ui_tr(CALC_NOT_FOUND));
        break;
    }
}

static const struct form solve_form = {
    .title = CALC_SOLVE,
    .fields = solve_fields, .count = 2, .columns = 1,
    .draw_results = solve_results, .changed = solve,
};

static void solve_draw(void)
{
    form_draw(&solve_form);
}

static bool solve_event(const struct ui_event *event)
{
    return form_event(&solve_form, event);
}

const struct ui_screen solve_screen = {
    .name = "solve", .enter = solve, .draw = solve_draw, .event = solve_event,
};
