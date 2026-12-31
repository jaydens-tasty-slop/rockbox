/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdint.h>
#include "maths.h"

#define HALF_PI     1.57079632679489661923
#define LOG_OF_10   2.30258509299404568402
#define SQRT_2      1.41421356237309504880

/* ln 2 in two parts: the first has zeros at its end, so that a small whole
 * number times it is exact */
#define LOG_OF_2_HIGH   6.93147180369123816490e-01
#define LOG_OF_2_LOW    1.90821492927058770002e-10

/* pi / 2 in three parts, for the same reason */
#define HALF_PI_HIGH    1.57079632673412561417e+00
#define HALF_PI_MIDDLE  6.07710050630396597660e-11
#define HALF_PI_LOW     2.02226624879595063154e-21

/* ---- the parts of a double ---- */

#define EXPONENT_BIAS   1023
#define FRACTION_BITS   52
#define FRACTION_MASK   ((1ull << FRACTION_BITS) - 1)

union double_bits { double value; uint64_t bits; };

static int binary_exponent(double x)
{
    union double_bits u = { .value = x };

    return (int)((u.bits >> FRACTION_BITS) & 0x7ff) - EXPONENT_BIAS;
}

/* 2 to a power, -1022..1023 */
static double power_of_two(int exponent)
{
    union double_bits u = {
        .bits = (uint64_t)(exponent + EXPONENT_BIAS) << FRACTION_BITS
    };

    return u.value;
}

bool maths_is_finite(double x)
{
    return binary_exponent(x) <= EXPONENT_BIAS;
}

double maths_abs(double x)
{
    return x < 0 ? -x : x;
}

/* ---- whole numbers ---- */

double maths_floor(double x)
{
    if (maths_abs(x) >= MATHS_MAX_WHOLE)
        return x;               /* it has no fraction */

    double whole = (double)(int64_t)x;
    return whole > x ? whole - 1 : whole;
}

double maths_round(double x)
{
    return x < 0 ? -maths_floor(0.5 - x) : maths_floor(x + 0.5);
}

bool maths_is_whole(double x)
{
    return maths_floor(x) == x;
}

double maths_snap(double x)
{
    double halves = maths_round(x * 2);
    double tolerance = 1e-15 * maths_abs(halves);

    return maths_abs(x * 2 - halves) <= tolerance ? halves / 2 : x;
}

/* ---- powers and logarithms ---- */

/* By squaring; `count` >= 0 */
static double whole_power(double x, int count)
{
    double result = 1;

    for (; count > 0; count >>= 1) {
        if (count & 1)
            result *= x;
        x *= x;
    }
    return result;
}

double maths_power_of_ten(int exponent)
{
    /* each right to the last bit, so that the product nearly is */
    static const double powers[] = {
        1e1, 1e2, 1e4, 1e8, 1e16, 1e32, 1e64, 1e128, 1e256
    };
    int left = exponent < 0 ? -exponent : exponent;
    double result = 1;

    for (int i = 0; left > 0 && i < 9; i++, left >>= 1)
        if (left & 1)
            result *= powers[i];
    return exponent < 0 ? 1 / result : result;
}

double maths_square_root(double x)
{
    double root;

    if (x <= 0 || !maths_is_finite(x))
        return x > 0 ? x : 0;
    if (x < 1e-290)             /* too near the smallest to halve exponents */
        return maths_square_root(x * 1e200) * 1e-100;

    /* within a factor of two, and each step doubles the digits */
    root = power_of_two(binary_exponent(x) >> 1);
    for (int i = 0; i < 6; i++)
        root = (root + x / root) / 2;

    double whole = maths_round(root);
    return whole * whole == x ? whole : root;
}

double maths_exp(double x)
{
    if (x > 709.7)
        return 1e308 * 10;      /* infinity */
    if (x < -708)
        return 0;

    /* e^x = 2^doublings * e^rest, |rest| < 0.35 */
    double doublings = maths_round(x / (LOG_OF_2_HIGH + LOG_OF_2_LOW));
    double rest = (x - doublings * LOG_OF_2_HIGH) - doublings * LOG_OF_2_LOW;
    double sum = 1;

    for (int i = 14; i > 0; i--)
        sum = 1 + sum * rest / i;
    return sum * power_of_two((int)doublings);
}

double maths_log(double x)
{
    int doublings = 0;

    if (x < 1e-300) {
        x *= power_of_two(100);
        doublings = -100;
    }
    int exponent = binary_exponent(x);
    double fraction = x / power_of_two(exponent);       /* 1..2 */
    if (fraction > SQRT_2) {
        fraction /= 2;
        exponent++;
    }
    doublings += exponent;

    /* ln f = 2 atanh((f - 1) / (f + 1)) */
    double t = (fraction - 1) / (fraction + 1), square = t * t;
    double sum = 0;

    for (int i = 23; i > 0; i -= 2)
        sum = sum * square + 1.0 / i;
    return doublings * LOG_OF_2_HIGH +
           (2 * t * sum + doublings * LOG_OF_2_LOW);
}

double maths_log10(double x)
{
    return maths_snap(maths_log(x) / LOG_OF_10);
}

double maths_power(double x, double exponent)
{
    double size = maths_abs(exponent);
    double whole = maths_floor(size);
    double result;

    if (x == 0)
        return exponent == 0 ? 1 : 0;
    if (whole > 2000) {         /* only a number near 1 stays in range */
        bool odd = maths_floor(whole / 2) * 2 != whole;
        result = maths_exp(size * maths_log(maths_abs(x)));
        if (x < 0 && odd)
            result = -result;
    } else {
        /* the whole part by multiplying keeps every digit */
        result = whole_power(x, (int)whole);
        if (whole != size)
            result = maths_snap(result * maths_exp((size - whole) *
                                                   maths_log(x)));
    }
    return exponent < 0 ? 1 / result : result;
}

double maths_root(double degree, double x)
{
    double size = maths_abs(x), root;

    if (x == 0)
        return 0;
    root = maths_exp(maths_log(size) / degree);
    /* a step of Newton's for the last digits */
    if (degree >= 2 && degree <= 64 && maths_is_whole(degree))
        root -= (root - size / whole_power(root, (int)degree - 1)) / degree;
    root = maths_snap(root);
    return x < 0 ? -root : root;
}

/* ---- angles ---- */

/* sin and cos of -pi/4..pi/4 */
static double sin_series(double x)
{
    double square = x * x, sum = 1;

    for (int i = 18; i > 0; i -= 2)
        sum = 1 - sum * square / (i * (i + 1));
    return x * sum;
}

static double cos_series(double x)
{
    double square = x * x, sum = 1;

    for (int i = 18; i > 0; i -= 2)
        sum = 1 - sum * square / (i * (i - 1));
    return sum;
}

/* The sine of the angle and `quarters` quarter turns more */
static double sin_and_quarters(double angle, bool degrees, int quarters)
{
    double turns, rest;

    if (degrees) {
        turns = maths_round(angle / 90);
        rest = (angle - turns * 90) * (MATHS_PI / 180);
    } else {
        turns = maths_round(angle / HALF_PI);
        rest = ((angle - turns * HALF_PI_HIGH) - turns * HALF_PI_MIDDLE) -
               turns * HALF_PI_LOW;
    }
    quarters = (int)((int64_t)turns + quarters) & 3;

    double result = quarters & 1 ? cos_series(rest) : sin_series(rest);
    if (maths_abs(result) < 1e-15)      /* sin(pi) with pi rounded */
        return 0;
    return maths_snap(quarters & 2 ? -result : result);
}

double maths_sin(double angle, bool degrees)
{
    return sin_and_quarters(angle, degrees, 0);
}

double maths_cos(double angle, bool degrees)
{
    return sin_and_quarters(angle, degrees, 1);
}

static double to_unit(double radians, bool degrees)
{
    return maths_snap(degrees ? radians * (180 / MATHS_PI) : radians);
}

/* 0..1 */
static double atan_series(double x)
{
    /* the tangent of half the angle, twice: at most 0.2 */
    x = x / (1 + maths_square_root(1 + x * x));
    x = x / (1 + maths_square_root(1 + x * x));

    double square = x * x, sum = 0;
    for (int i = 23; i > 0; i -= 2)
        sum = 1.0 / i - sum * square;
    return 4 * x * sum;
}

static double atan_radians(double x)
{
    double size = maths_abs(x);
    double angle = size > 1 ? HALF_PI - atan_series(1 / size)
                            : atan_series(size);

    return x < 0 ? -angle : angle;
}

double maths_atan(double x, bool degrees)
{
    return to_unit(atan_radians(x), degrees);
}

double maths_asin(double x, bool degrees)
{
    double beside = maths_square_root((1 - x) * (1 + x));

    if (beside == 0)
        return to_unit(x < 0 ? -HALF_PI : HALF_PI, degrees);
    return to_unit(atan_radians(x / beside), degrees);
}

double maths_acos(double x, bool degrees)
{
    if (x <= -1)
        return to_unit(MATHS_PI, degrees);
    return to_unit(2 * atan_radians(maths_square_root((1 - x) / (1 + x))),
                   degrees);
}

/* ---- counting ---- */

double maths_factorial(double n)
{
    double result = 1;

    for (int i = 2; i <= (int)n; i++)
        result *= i;
    return result;
}

/* The loops end soon: a long one has overflowed by then */
double maths_combinations(double n, double k)
{
    double result = 1;

    if (k > n - k)
        k = n - k;
    for (double i = 1; i <= k && maths_is_finite(result); i++)
        result = maths_round(result * (n - k + i) / i);
    return result;
}

double maths_permutations(double n, double k)
{
    double result = 1;

    for (double i = 0; i < k && maths_is_finite(result); i++)
        result *= n - i;
    return result;
}
