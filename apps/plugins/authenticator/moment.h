/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The time, and what it says about a code. */
#ifndef AUTHENTICATOR_MOMENT_H
#define AUTHENTICATOR_MOMENT_H

#include "accounts.h"
#include "lib/set_clock.h"

struct moment {
    bool is_set;                /* false: the player's clock is not set */
    struct tm local;
    time_t utc;
    int milliseconds;           /* since the second began */
};

struct moment moment_now(void);
/* Only the time of day in it is right */
struct tm moment_utc_time_of_day(const struct moment *moment);

/* For a timed account that is usable */
uint64_t moment_step(const struct moment *moment,
                     const struct account *account);
int moment_milliseconds_left(const struct moment *moment,
                             const struct account *account);

/* The nearest to the present that is known, to start setting the clock at */
struct tm moment_best_guess(void);

#endif
