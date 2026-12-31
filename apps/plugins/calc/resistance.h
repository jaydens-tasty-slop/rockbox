/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Resistors: their colour code, and the values they are made in. */
#ifndef CALC_RESISTANCE_H
#define CALC_RESISTANCE_H

#include <stdbool.h>
#include <stdint.h>

enum band_color {
    BAND_BLACK, BAND_BROWN, BAND_RED, BAND_ORANGE, BAND_YELLOW, BAND_GREEN,
    BAND_BLUE, BAND_VIOLET, BAND_GREY, BAND_WHITE, BAND_GOLD, BAND_SILVER,
    BAND_NONE,                  /* the tolerance only: 20 % */
    BAND_COLORS
};

/* Digits, then the power of ten to multiply by, then the tolerance */
#define MAX_BANDS 5

struct resistor {
    uint8_t bands[MAX_BANDS];
    uint8_t count;              /* 4 or 5 */
};

bool resistor_is_valid(const struct resistor *resistor);
/* Can this band have this colour? */
bool resistor_allows(const struct resistor *resistor, int band,
                     enum band_color color);
double resistor_ohms(const struct resistor *resistor);
/* In percent */
double resistor_tolerance(const struct resistor *resistor);
/* The bands nearest to a value, the tolerance kept; false: out of range */
bool resistor_set_ohms(struct resistor *resistor, double ohms);
/* Between 4 and 5 bands, with the nearest value */
void resistor_set_count(struct resistor *resistor, int count);

/* The value resistors are made in (E12 or E24) that is nearest, or the next
 * that is no smaller */
double resistance_nearest(double ohms, int series);
double resistance_at_least(double ohms, int series);

/* "4.7k": with k, M or G. `text` holds NUMBER_TEXT_SIZE. */
void resistance_format(char *text, double ohms);

#endif
