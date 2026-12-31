/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Small sums. This needs nothing else, so what an app works out without
 * drawing can use it too, also in its tests on a PC. */
#ifndef PLUGIN_UI_NUMBERS_H
#define PLUGIN_UI_NUMBERS_H

/* `value`, but at least `low` and at most `high`. With nothing between them
 * (the last row of an empty list, 0 to -1) it is `low`. */
static inline int ui_clamp(int value, int low, int high)
{
    if (value > high)
        value = high;
    return value < low ? low : value;
}

/* The root's whole part */
int ui_square_root(unsigned number);

/* month: 1 to 12 */
int ui_days_in_month(int year, int month);

#endif
