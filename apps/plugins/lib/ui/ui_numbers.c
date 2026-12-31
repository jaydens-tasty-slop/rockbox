/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdbool.h>
#include "ui_numbers.h"

int ui_square_root(unsigned number)
{
    unsigned root = 0, bit = 1u << 30;

    while (bit > number)
        bit >>= 2;
    for (; bit; bit >>= 2) {
        if (number >= root + bit) {
            number -= root + bit;
            root = (root >> 1) + bit;
        } else
            root >>= 1;
    }
    return root;
}

int ui_days_in_month(int year, int month)
{
    static const unsigned char days[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    bool is_leap_year = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;

    return days[month - 1] + (month == 2 && is_leap_year ? 1 : 0);
}
