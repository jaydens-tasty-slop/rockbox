/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "maths.h"
#include "number.h"
#include "resistance.h"

static int digit_bands(const struct resistor *resistor)
{
    return resistor->count - 2;
}

static int multiplier_band(const struct resistor *resistor)
{
    return resistor->count - 2;
}

static int tolerance_band(const struct resistor *resistor)
{
    return resistor->count - 1;
}

/* In hundredths of a percent; 0: not a tolerance */
static const uint16_t tolerances[BAND_COLORS] = {
    [BAND_BROWN] = 100, [BAND_RED] = 200, [BAND_GREEN] = 50, [BAND_BLUE] = 25,
    [BAND_VIOLET] = 10, [BAND_GREY] = 5, [BAND_GOLD] = 500,
    [BAND_SILVER] = 1000, [BAND_NONE] = 2000,
};

bool resistor_allows(const struct resistor *resistor, int band,
                     enum band_color color)
{
    if (band == tolerance_band(resistor))
        return tolerances[color] != 0;
    if (band == multiplier_band(resistor))
        return color <= BAND_SILVER;
    return color <= BAND_WHITE;
}

bool resistor_is_valid(const struct resistor *resistor)
{
    if (resistor->count != 4 && resistor->count != 5)
        return false;
    for (int band = 0; band < resistor->count; band++)
        if (resistor->bands[band] >= BAND_COLORS ||
            !resistor_allows(resistor, band, resistor->bands[band]))
            return false;
    return true;
}

static int multiplier_exponent(enum band_color color)
{
    return color == BAND_GOLD ? -1 : color == BAND_SILVER ? -2 : (int)color;
}

static enum band_color multiplier_color(int exponent)
{
    return exponent == -1 ? BAND_GOLD
         : exponent == -2 ? BAND_SILVER : (enum band_color)exponent;
}

/* x * 10^exponent; dividing by a whole power keeps 0.1 exact */
static double scale(double x, int exponent)
{
    return exponent < 0 ? x / maths_power_of_ten(-exponent)
                        : x * maths_power_of_ten(exponent);
}

double resistor_ohms(const struct resistor *resistor)
{
    int digits = 0;

    for (int band = 0; band < digit_bands(resistor); band++)
        digits = digits * 10 + resistor->bands[band];
    return scale(digits, multiplier_exponent(
                             resistor->bands[multiplier_band(resistor)]));
}

double resistor_tolerance(const struct resistor *resistor)
{
    return tolerances[resistor->bands[tolerance_band(resistor)]] / 100.0;
}

bool resistor_set_ohms(struct resistor *resistor, double ohms)
{
    int limit = digit_bands(resistor) == 3 ? 1000 : 100;
    int exponent = -2;

    if (ohms < 0)
        return false;
    while (exponent <= 9 && maths_round(scale(ohms, -exponent)) >= limit)
        exponent++;
    if (exponent > 9)
        return false;
    if (ohms == 0)
        exponent = 0;

    int digits = (int)maths_round(scale(ohms, -exponent));
    for (int band = digit_bands(resistor) - 1; band >= 0; band--) {
        resistor->bands[band] = digits % 10;
        digits /= 10;
    }
    resistor->bands[multiplier_band(resistor)] = multiplier_color(exponent);
    return true;
}

void resistor_set_count(struct resistor *resistor, int count)
{
    double ohms = resistor_ohms(resistor);
    uint8_t tolerance = resistor->bands[tolerance_band(resistor)];

    resistor->count = count;
    resistor->bands[tolerance_band(resistor)] = tolerance;
    /* five bands reach a tenth as far down */
    if (!resistor_set_ohms(resistor, ohms))
        resistor_set_ohms(resistor, 0);
}

/* ---- the values they are made in ---- */

static const uint8_t made_values[] = {          /* E24; every other is E12 */
    10, 11, 12, 13, 15, 16, 18, 20, 22, 24, 27, 30,
    33, 36, 39, 43, 47, 51, 56, 62, 68, 75, 82, 91, 100
};

/* The made value just above or at `ohms`, and the one below that */
static void find_made(double ohms, int series, double *below, double *above)
{
    int step = 24 / series, last = 24;
    int exponent = (int)maths_floor(maths_log10(ohms)) - 1;

    *below = *above = scale(made_values[0], exponent);
    for (int i = step; i <= last && *above < ohms * (1 - 1e-12); i += step) {
        *below = *above;
        *above = scale(made_values[i], exponent);
    }
}

double resistance_at_least(double ohms, int series)
{
    double below, above;

    if (ohms <= 0)
        return 0;
    find_made(ohms, series, &below, &above);
    return above;
}

double resistance_nearest(double ohms, int series)
{
    double below, above;

    if (ohms <= 0)
        return 0;
    find_made(ohms, series, &below, &above);
    return ohms / below < above / ohms ? below : above;
}

void resistance_format(char *text, double ohms)
{
    static const char prefixes[] = { '\0', 'k', 'M', 'G' };
    int thousands = 0;

    while (thousands < 3 && ohms >= 999.95) {
        ohms /= 1000;
        thousands++;
    }
    number_format(text, ohms, ohms >= 1000 ? 6 : 4);
    if (thousands > 0) {
        while (*text)
            text++;
        text[0] = prefixes[thousands];
        text[1] = '\0';
    }
}
