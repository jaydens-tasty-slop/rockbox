/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * A critically damped spring, for motion that settles as a phone's does:
 * screen transitions (transition.c) and a list's ends (bitmap/list.c).
 */
#ifndef _GUI_SPRING_H_
#define _GUI_SPRING_H_

#include <inttypes.h>
#include "fixedpoint.h"

/* A critically damped spring at rest at 0, let go at A (Q16) moving at V
 * (Q16 per second), with natural frequency OMEGA (per second): where it is
 * T us later, (A + (V + OMEGA A) T) e^(-OMEGA T), Q16 */
static inline int32_t spring(int32_t a, int32_t v, int omega, uint32_t t)
{
    const int64_t b = v + (int64_t)omega * a;
    const int64_t at = a + b * t / 1000000;
    const int64_t u = (int64_t)omega * t * 65536 / 1000000;    /* OMEGA T, Q16 */
    if (u > 16 * 65536)
        return 0;
    /* e^-u as 10^(-u log10(e)); 28462: log10(e), Q16 */
    return (int32_t)(at * fp_exp10(-(long)(u * 28462 >> 16), 16) >> 16);
}

#endif /* _GUI_SPRING_H_ */
