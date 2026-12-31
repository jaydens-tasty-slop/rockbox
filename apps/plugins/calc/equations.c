/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "equations.h"
#include "maths.h"

enum roots solve_quadratic(double a, double b, double c,
                           double *first, double *second)
{
    double discriminant = b * b - 4 * a * c;
    double error = 4e-16 * (b * b + maths_abs(4 * a * c));

    *first = *second = 0;
    if (a == 0) {
        if (b == 0)
            return c == 0 ? ROOTS_ALL : ROOTS_NONE;
        *first = maths_snap(-c / b);
        return ROOTS_ONE;
    }
    if (maths_abs(discriminant) <= error) {
        *first = *second = maths_snap(-b / (2 * a));
        return ROOTS_ONE;
    }
    if (discriminant < 0) {
        *first = maths_snap(-b / (2 * a));
        *second = maths_snap(maths_square_root(-discriminant) /
                             (2 * maths_abs(a)));
        return ROOTS_COMPLEX;
    }
    /* add what has the same sign, so that no digits cancel; the other root
     * follows from the product of the two */
    double root = maths_square_root(discriminant);
    double sum = -(b + (b < 0 ? -root : root)) / 2;
    double one = maths_snap(sum / a), other = maths_snap(c / sum);
    *first = one < other ? one : other;
    *second = one < other ? other : one;
    return ROOTS_TWO;
}

/* a d - b c, with 0 for what is only rounding errors */
static double determinant(double a, double b, double c, double d)
{
    double value = a * d - b * c;
    double error = 4e-16 * (maths_abs(a * d) + maths_abs(b * c));

    return maths_abs(value) <= error ? 0 : value;
}

enum roots solve_pair(const double upper[3], const double lower[3],
                      double *x, double *y)
{
    double both = determinant(upper[0], upper[1], lower[0], lower[1]);
    double for_x = determinant(upper[2], upper[1], lower[2], lower[1]);
    double for_y = determinant(upper[0], upper[2], lower[0], lower[2]);
    bool upper_empty = upper[0] == 0 && upper[1] == 0;
    bool lower_empty = lower[0] == 0 && lower[1] == 0;

    *x = *y = 0;
    if (both != 0) {
        *x = maths_snap(for_x / both);
        *y = maths_snap(for_y / both);
        return ROOTS_ONE;
    }
    if ((upper_empty && upper[2] != 0) || (lower_empty && lower[2] != 0) ||
        for_x != 0 || for_y != 0)
        return ROOTS_NONE;
    return ROOTS_ALL;
}

/* ---- any function ---- */

#define SEARCH_STEPS    120
#define SEARCH_FIRST    0.05
#define SEARCH_GROWTH   1.2
#define HALVINGS        80
#define NEWTON_STEPS    60

struct point { double x, y; bool valid; };

static struct point point_at(real_function function, double x)
{
    struct point point = { .x = x };

    point.valid = function(x, &point.y);
    return point;
}

static bool crosses(struct point a, struct point b)
{
    return a.valid && b.valid && (a.y < 0) != (b.y < 0);
}

/* Between two points on either side of zero. false: it jumps there, as the
 * tangent does at 90 degrees. */
static bool halve(real_function function, struct point low, struct point high,
                  double *x)
{
    double before = maths_abs(low.y) + maths_abs(high.y);

    for (int i = 0; i < HALVINGS; i++) {
        struct point middle = point_at(function, low.x + (high.x - low.x) / 2);

        if (!middle.valid || middle.x == low.x || middle.x == high.x)
            break;
        if (crosses(low, middle))
            high = middle;
        else
            low = middle;
    }
    *x = maths_snap(maths_abs(low.y) < maths_abs(high.y) ? low.x : high.x);
    return maths_abs(low.y) + maths_abs(high.y) <= before;
}

/* Look further and further away on both sides of the start */
static bool search_outwards(real_function function, double start, double *x)
{
    struct point left = point_at(function, start), right = left;
    double distance = SEARCH_FIRST;

    for (int i = 0; i < SEARCH_STEPS; i++, distance *= SEARCH_GROWTH) {
        struct point next_left = point_at(function, start - distance);
        struct point next_right = point_at(function, start + distance);

        if (crosses(right, next_right) &&
            halve(function, right, next_right, x))
            return true;
        if (crosses(next_left, left) && halve(function, next_left, left, x))
            return true;
        left = next_left;
        right = next_right;
    }
    return false;
}

/* Where the curve touches zero without crossing it */
static bool newton(real_function function, double start, double *x)
{
    const double step = 1e-6;
    double at = start;

    for (int i = 0; i < NEWTON_STEPS; i++) {
        struct point here = point_at(function, at);
        struct point beside = point_at(function, at + step);

        if (!here.valid || !beside.valid)
            return false;
        if (maths_abs(here.y) < 1e-12) {
            /* near a double root the last digits are lost: a round number
             * close by is what was meant if it does as well */
            double rounded = maths_round(at * 1e4) / 1e4;
            struct point there = point_at(function, rounded);
            bool as_good = there.valid &&
                           maths_abs(there.y) <= maths_abs(here.y);
            *x = as_good ? rounded : at;
            return true;
        }
        if (beside.y == here.y)
            return false;
        at -= here.y * step / (beside.y - here.y);
    }
    return false;
}

bool solve_function(real_function function, double start, double *x)
{
    struct point first = point_at(function, start);

    *x = start;
    if (first.valid && first.y == 0)
        return true;
    return search_outwards(function, start, x) || newton(function, start, x);
}
