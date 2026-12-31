/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "moment.h"

/* The clock gives whole seconds: count the ticks since it last changed */
static int milliseconds_since(time_t second)
{
    static time_t last_second;
    static long changed_at;

    if (second != last_second) {
        last_second = second;
        changed_at = *rb->current_tick;
    }
    return MIN((*rb->current_tick - changed_at) * 1000 / HZ, 999);
}

struct moment moment_now(void)
{
    struct moment now = { .local = *rb->get_time() };
    struct tm copy = now.local;         /* mktime() writes to it */

    now.is_set = clock_is_set(&now.local);
    now.utc = rb->mktime(&copy) - accounts.zone;
    now.milliseconds = milliseconds_since(now.utc);
    return now;
}

struct tm moment_utc_time_of_day(const struct moment *moment)
{
    /* from 2038 on the players' time_t is negative */
    time_t second = (uint32_t)moment->utc % (24 * 60 * 60);
    struct tm utc;

    rb->gmtime_r(&second, &utc);
    return utc;
}

uint64_t moment_step(const struct moment *moment,
                     const struct account *account)
{
    return moment->utc / account_period(account);
}

int moment_milliseconds_left(const struct moment *moment,
                             const struct account *account)
{
    uint32_t period = account_period(account);

    return (period - (uint32_t)(moment->utc % period)) * 1000 -
           moment->milliseconds;
}

struct tm moment_best_guess(void)
{
    struct moment now = moment_now();
    struct tm built = build_time();

    built.tm_hour = 12;
    built.tm_min = 0;
    return now.is_set ? now.local : built;
}
