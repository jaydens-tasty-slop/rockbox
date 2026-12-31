/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "tapping.h"

#define MAX_TAPS    9                   /* the tempo is of the last 8 beats */
#define PAUSE       (HZ * 22 / 10)      /* longer: a new count */

static long taps[MAX_TAPS];             /* when they came, oldest first */
static int count;

static void restart_from(long tick)
{
    taps[0] = tick;
    count = 1;
}

static void add(long now)
{
    if (count == MAX_TAPS) {
        memmove(taps, taps + 1, sizeof(taps) - sizeof(taps[0]));
        count--;
    }
    taps[count++] = now;
}

/* Half as long again as the others, or as short */
static bool is_other_pace(long now)
{
    long last = now - taps[count - 1];
    long span = taps[count - 1] - taps[0];
    int gaps = count - 1;

    return gaps > 0 && (2 * last * gaps > 3 * span ||
                        3 * last * gaps < 2 * span);
}

int tapping_add(long now)
{
    if (count == 0 || now - taps[count - 1] > PAUSE ||
        now == taps[count - 1]) {
        restart_from(now);
        return 0;
    }
    if (is_other_pace(now))
        restart_from(taps[count - 1]);
    add(now);

    long span = now - taps[0];
    return (60 * HZ * (count - 1) + span / 2) / span;
}

bool tapping_given_up(long now)
{
    if (count != 1 || now - taps[0] <= PAUSE)
        return false;
    count = 0;
    return true;
}
