/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For the tests of Rockie Talkie's plain C files */
#ifndef TALKIE_CHECK_H
#define TALKIE_CHECK_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #what); exit(1); } \
    } while (0)

static inline double decibels(double power_ratio)
{
    return 10 * log10(power_ratio + 1e-12);
}

#endif
