/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "work.h"

#define SLICE_TICKS MAX(HZ * 3 / 100, 1)
#define SHOW_TICKS  (HZ / 5)

bool work_do_some(bool (*step)(void))
{
    long end = *rb->current_tick + SLICE_TICKS;

    while (TIME_BEFORE(*rb->current_tick, end)) {
        if (!step())
            return false;
        rb->yield();
    }
    return true;
}

bool work_shows_now(void)
{
    static long last;

    if (TIME_BEFORE(*rb->current_tick, last + SHOW_TICKS))
        return false;
    last = *rb->current_tick;
    return true;
}
