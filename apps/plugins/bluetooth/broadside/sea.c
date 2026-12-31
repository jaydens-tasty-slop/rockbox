/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef MP_NATIVE_TEST
#include <string.h>
#else
#include "plugin.h"
#define memset rb->memset
#endif
#include "sea.h"

#define NEAR_A_HIT  30          /* counts as much as so many other ways */

const uint8_t ship_lengths[SHIPS] = { 4, 3, 3, 2, 2 };

int ship_square(struct ship ship, int i)
{
    return ship.place + i * (ship.upright ? SEA_SIZE : 1);
}

static bool in_the_sea(int length, struct ship ship)
{
    int start = ship.upright ? ship.place / SEA_SIZE : ship.place % SEA_SIZE;

    return ship.place < SEA_PLACES && start + length <= SEA_SIZE;
}

static bool ship_covers(int length, struct ship ship, int place)
{
    for (int i = 0; i < length; i++)
        if (ship_square(ship, i) == place)
            return true;
    return false;
}

/* ---- The own sea ---- */

int fleet_ship_at(const struct fleet *fleet, int place)
{
    for (int i = 0; i < SHIPS; i++)
        if (ship_covers(ship_lengths[i], fleet->ships[i], place))
            return i;
    return -1;
}

static bool ships_cross(int length, struct ship ship, int other_length,
                        struct ship other)
{
    for (int i = 0; i < length; i++)
        if (ship_covers(other_length, other, ship_square(ship, i)))
            return true;
    return false;
}

/* Only the first `count` ships are there yet */
static bool fits_among(const struct fleet *fleet, int count, int index,
                       struct ship ship)
{
    if (!in_the_sea(ship_lengths[index], ship))
        return false;
    for (int i = 0; i < count; i++)
        if (i != index && ships_cross(ship_lengths[index], ship,
                                      ship_lengths[i], fleet->ships[i]))
            return false;
    return true;
}

bool fleet_ship_fits(const struct fleet *fleet, int index, struct ship ship)
{
    return fits_among(fleet, SHIPS, index, ship);
}

void fleet_place(struct fleet *fleet, int (*random)(void))
{
    memset(fleet, 0, sizeof(*fleet));
    for (int i = 0; i < SHIPS; i++)
        do
        {
            fleet->ships[i].place = random() % SEA_PLACES;
            fleet->ships[i].upright = random() / 16 % 2;
        } while (!fits_among(fleet, i, i, fleet->ships[i]));
}

bool fleet_is_sunk(const struct fleet *fleet, int index)
{
    for (int i = 0; i < ship_lengths[index]; i++)
        if (!fleet->shot[ship_square(fleet->ships[index], i)])
            return false;
    return true;
}

bool fleet_is_lost(const struct fleet *fleet)
{
    for (int i = 0; i < SHIPS; i++)
        if (!fleet_is_sunk(fleet, i))
            return false;
    return true;
}

bool fleet_take_shot(struct fleet *fleet, int place,
                     struct shot_result *result)
{
    int ship;

    if (place < 0 || place >= SEA_PLACES || fleet->shot[place])
        return false;
    fleet->shot[place] = true;
    ship = fleet_ship_at(fleet, place);
    *result = (struct shot_result) { .place = place, .hit = ship >= 0,
                                     .sunk = -1 };
    if (ship >= 0 && fleet_is_sunk(fleet, ship))
    {
        result->sunk = ship;
        result->ship = fleet->ships[ship];
        result->lost = fleet_is_lost(fleet);
    }
    return true;
}

/* ---- What is known of the other sea ---- */

void chart_clear(struct chart *chart)
{
    memset(chart, 0, sizeof(*chart));
}

/* All hit but the last square, which is `last` */
static bool could_sink(const struct chart *chart, int index, struct ship ship,
                       int last)
{
    if (!in_the_sea(ship_lengths[index], ship)
        || !ship_covers(ship_lengths[index], ship, last))
        return false;
    for (int i = 0; i < ship_lengths[index]; i++)
    {
        int place = ship_square(ship, i);
        if (place != last && chart->marks[place] != CHART_HIT)
            return false;
    }
    return true;
}

bool chart_enter(struct chart *chart, const struct shot_result *result)
{
    int sunk = result->sunk;

    if (result->place >= SEA_PLACES
        || chart->marks[result->place] != CHART_UNKNOWN || sunk >= SHIPS)
        return false;
    if (sunk >= 0 && (!result->hit || chart->sunk[sunk]
                      || !could_sink(chart, sunk, result->ship,
                                     result->place)))
        return false;
    chart->marks[result->place] = result->hit ? CHART_HIT : CHART_MISS;
    if (sunk < 0)
        return true;
    chart->sunk[sunk] = true;
    chart->sunk_at[sunk] = result->ship;
    for (int i = 0; i < ship_lengths[sunk]; i++)
        chart->marks[ship_square(result->ship, i)] = CHART_SUNK;
    return true;
}

/* ---- The computer ---- */

/* How much speaks for a ship lying there: 0 if it can't */
static int likelihood(const struct chart *chart, int length, struct ship ship)
{
    int weight = 1;

    if (!in_the_sea(length, ship))
        return 0;
    for (int i = 0; i < length; i++)
    {
        int mark = chart->marks[ship_square(ship, i)];
        if (mark == CHART_MISS || mark == CHART_SUNK)
            return 0;
        if (mark == CHART_HIT)
            weight *= NEAR_A_HIT;
    }
    return weight;
}

static void add_ship(const struct chart *chart, int length, struct ship ship,
                     int *weights)
{
    int weight = likelihood(chart, length, ship);

    if (weight > 0)
        for (int i = 0; i < length; i++)
            weights[ship_square(ship, i)] += weight;
}

static void weigh_places(const struct chart *chart, int *weights)
{
    for (int i = 0; i < SHIPS * SEA_PLACES * 2; i++)
    {
        int index = i / (SEA_PLACES * 2);
        struct ship ship = { i / 2 % SEA_PLACES, i % 2 };
        if (!chart->sunk[index])
            add_ship(chart, ship_lengths[index], ship, weights);
    }
}

int chart_best_shot(const struct chart *chart, int (*random)(void))
{
    static int weights[SEA_PLACES];
    int best = -1, equal = 0;

    memset(weights, 0, sizeof(weights));
    weigh_places(chart, weights);
    for (int i = 0; i < SEA_PLACES; i++)
    {
        if (chart->marks[i] != CHART_UNKNOWN)
            continue;
        if (best < 0 || weights[i] > weights[best])
        {
            best = i;
            equal = 1;
        }
        else if (weights[i] == weights[best] && random() % ++equal == 0)
            best = i;               /* each of the equals as likely */
    }
    return best;
}
