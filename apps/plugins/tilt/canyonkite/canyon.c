/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include "canyon.h"
#include "lib/tilt/angle.h"

/* ---- the canyon ---- */

int canyon_noise(const struct canyon *canyon, int slice, int which, int limit)
{
    unsigned hash = canyon->seed + (unsigned)slice * 2654435761u +
                    (unsigned)which * 2246822519u;

    hash ^= hash >> 15;
    hash *= 3266489917u;
    hash ^= hash >> 13;
    return hash % (unsigned)limit;
}

/* `degrees` a slice along a wave whose phase the seed gives */
static int wave(const struct canyon *canyon, int slice, int degrees,
                int which)
{
    int phase = canyon_noise(canyon, 0, which, 360);

    return sine(DEGREES((slice * degrees + phase) % 360));
}

int canyon_middle(const struct canyon *canyon, int slice)
{
    /* it starts straight ahead */
    int bend = ui_clamp(slice, 0, 12);

    return (wave(canyon, slice, 6, 1) * 4 * UNIT / 1000 +
            wave(canyon, slice, 17, 2) * 6 * UNIT / 5 / 1000) * bend / 12;
}

int canyon_half_width(const struct canyon *canyon, int slice)
{
    return UNIT * 16 / 5 + wave(canyon, slice, 13, 3) * UNIT * 4 / 5 / 1000;
}

static int between(int from, int to, int z)
{
    return from + (to - from) * (z % SLICE) / SLICE;
}

int canyon_middle_at(const struct canyon *canyon, int z)
{
    return between(canyon_middle(canyon, z / SLICE),
                   canyon_middle(canyon, z / SLICE + 1), z);
}

struct ring canyon_ring(const struct canyon *canyon, int number)
{
    int slice = FIRST_RING + number * RING_EVERY;
    int room = canyon_half_width(canyon, slice) - RING_RADIUS - UNIT / 2;

    return (struct ring){
        .x = canyon_middle(canyon, slice) - room +
             canyon_noise(canyon, slice, 4, 2 * room),
        .y = UNIT * 3 / 2 + canyon_noise(canyon, slice, 5, UNIT * 5 / 2),
        .z = slice * SLICE,
    };
}

/* ---- the flight ---- */

#define STARTING_SPEED (9 * UNIT / STEPS_A_SECOND)
#define FASTEST        (15 * UNIT / STEPS_A_SECOND)
/* It gets faster by 1/50 unit a second with each ring */
#define FASTER_AFTER   5

/* So far is as fast as it goes to the side, and up or down */
#define FULL_LEAN    DEGREES(18)
#define FASTEST_SIDE (9 * UNIT / STEPS_A_SECOND)
#define FASTEST_UP   (6 * UNIT / STEPS_A_SECOND)
#define SLUGGISH     6                  /* steps to follow the hand */

#define CLOCK        (30 * STEPS_A_SECOND)
#define MOST_CLOCK   (60 * STEPS_A_SECOND)
#define HIT_COSTS    STEPS_A_SECOND
#define UNHURT       (STEPS_A_SECOND / 2)
#define KITE_REACH   (UNIT / 2)

void flight_begin(struct flight *flight, unsigned seed, bool has_clock)
{
    *flight = (struct flight){
        .canyon.seed = seed, .y = UNIT * 5 / 2, .steps_left = CLOCK,
        .has_clock = has_clock,
    };
}

int flight_speed(const struct flight *flight)
{
    return smaller(STARTING_SPEED + flight->rings * 2 / FASTER_AFTER,
                   FASTEST);
}

/* A ring gives back the time to the next one and a little more, later a
 * little less: every flight ends */
static void wind_clock(struct flight *flight)
{
    int to_next = RING_EVERY * SLICE / flight_speed(flight);
    int percent = larger(120 - flight->rings / 2, 50);

    flight->steps_left = smaller(flight->steps_left +
                                 to_next * percent / 100, MOST_CLOCK);
}

static int follow(int speed, int lean, int fastest)
{
    int wanted = ui_clamp(lean, -FULL_LEAN, FULL_LEAN) * fastest / FULL_LEAN;
    int change = (wanted - speed) / SLUGGISH;

    return change ? speed + change : approach(speed, wanted, 1);
}

/* true: it ran into the ground or a wall and was thrown back */
static bool keep_inside(struct flight *flight)
{
    int slice = flight->z / SLICE;
    int half_width = between(canyon_half_width(&flight->canyon, slice),
                             canyon_half_width(&flight->canyon, slice + 1),
                             flight->z);
    /* the walls lean back */
    int room = half_width - KITE_REACH + flight->y / 12;
    int aside = flight->x - canyon_middle_at(&flight->canyon, flight->z);

    flight->y = ui_clamp(flight->y, LOWEST, HIGHEST);
    if (abs(aside) <= room)
        return false;
    flight->x += ui_clamp(aside, -room, room) - aside;
    if ((flight->speed_x > 0) == (aside > 0))
        flight->speed_x = -flight->speed_x / 2;
    return true;
}

static enum flight_event meet_ring(struct flight *flight)
{
    struct ring ring = canyon_ring(&flight->canyon, flight->next_ring);
    int dx = flight->x - ring.x, dy = flight->y - ring.y;

    if (flight->z < ring.z)
        return FLIES;
    flight->next_ring++;
    if (dx * dx + dy * dy > RING_RADIUS * RING_RADIUS)
        return PAST_RING;
    flight->rings++;
    wind_clock(flight);
    return THROUGH_RING;
}

enum flight_event flight_step(struct flight *flight, int lean_x, int lean_y)
{
    enum flight_event event;

    flight->speed_x = follow(flight->speed_x, lean_x, FASTEST_SIDE);
    flight->speed_y = follow(flight->speed_y, lean_y, FASTEST_UP);
    flight->x += flight->speed_x;
    flight->y += flight->speed_y;
    flight->z += flight_speed(flight);
    if (flight->has_clock)
        flight->steps_left--;
    flight->unhurt_for = larger(flight->unhurt_for - 1, 0);

    event = meet_ring(flight);
    if (keep_inside(flight) && flight->unhurt_for == 0) {
        flight->unhurt_for = UNHURT;
        if (flight->has_clock)
            flight->steps_left -= HIT_COSTS;
        if (event == FLIES)
            event = HITS_CANYON;
    }
    flight->steps_left = larger(flight->steps_left, 0);
    return event;
}
