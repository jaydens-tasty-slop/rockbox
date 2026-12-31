/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Flies Canyon Kite on a PC. A good hand (its lean changes by 100 degrees a second, 0.1 s late) must
 * get through nearly all the rings, since otherwise some can't be reached;
 * and its flights must end. A hand that does nothing must not last. */
#include <stdio.h>
#include <stdlib.h>
#include "../canyonkite/canyon.h"
#include "lib/tilt/angle.h"

#define FLIGHTS 300
#define DELAY   5

static int compare(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

static int fly(unsigned seed, bool steers, int *missed, int *hits, int *steps)
{
    struct flight flight, seen[DELAY];
    int lean_x = 0, lean_y = 0;

    flight_begin(&flight, seed, true);
    for (int i = 0; i < DELAY; i++)
        seen[i] = flight;
    for (*steps = 0; flight.steps_left > 0; ++*steps) {
        struct flight now = seen[*steps % DELAY];
        struct ring ring = canyon_ring(&now.canyon, now.next_ring);
        int wait = larger((ring.z - now.z) / flight_speed(&now), 8);
        /* near the ring for the ring, before that along the canyon */
        int target = wait > 60 ? canyon_middle_at(&now.canyon,
                                                  now.z + 10 * UNIT) : ring.x;
        int ahead = wait > 60 ? 10 * UNIT / flight_speed(&now) : wait;
        enum flight_event event;

        seen[*steps % DELAY] = flight;
        if (steers) {
            lean_x = approach(lean_x, ui_clamp((target - now.x) * 2000 / 92 /
                                               larger(ahead * 2 / 3, 6),
                                               -2000, 2000), 200);
            lean_y = approach(lean_y, ui_clamp((ring.y - now.y) * 2000 / 61 /
                                               larger(wait / 2, 6),
                                               -2000, 2000), 200);
        }
        event = flight_step(&flight, lean_x, lean_y);
        *missed += event == PAST_RING;
        *hits += event == HITS_CANYON;
        if (*steps > 50 * 1200)
            break;
    }
    return flight.rings;
}

int main(void)
{
    static int rings[FLIGHTS];
    int missed = 0, hits = 0, longest = 0, total = 0, steps, idle = 0;

    for (int i = 0; i < FLIGHTS; i++) {
        rings[i] = fly(i * 7919 + 1, true, &missed, &hits, &steps);
        total += rings[i];
        longest = larger(longest, steps);
    }
    qsort(rings, FLIGHTS, sizeof(rings[0]), compare);
    printf("rings: lowest %d, half %d, best %d; missed %d of %d, "
           "%d hits; longest %d s\n", rings[0], rings[FLIGHTS / 2],
           rings[FLIGHTS - 1], missed, total + missed, hits, longest / 50);
    for (int i = 0; i < FLIGHTS; i++) {
        int m = 0, h = 0;

        fly(i, false, &m, &h, &steps);
        idle = larger(idle, steps);
    }
    printf("a hand that does nothing: at most %d s\n", idle / 50);
    return missed * 20 > total || longest > 50 * 1000 || idle > 50 * 60;
}
