/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tests of broadside/sea.c: whole games of the computer against a fleet */
#include <stdio.h>
#include <stdlib.h>
#include "../broadside/sea.h"

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED sea_test.c:%d: %s\n", __LINE__, #what); return -1; } } while (0)

/* The shots it took, or -1 */
static int play(void)
{
    struct fleet fleet;
    struct chart chart;
    struct shot_result result;
    int shots = 0;

    fleet_place(&fleet, rand);
    for (int i = 0; i < SHIPS; i++)
        CHECK(fleet_ship_fits(&fleet, i, fleet.ships[i]));
    chart_clear(&chart);
    do
    {
        int place = chart_best_shot(&chart, rand);
        CHECK(place >= 0);
        CHECK(fleet_take_shot(&fleet, place, &result));
        CHECK(!fleet_take_shot(&fleet, place, &result) || !"shot twice");
        CHECK(result.hit == (fleet_ship_at(&fleet, place) >= 0));
        CHECK(chart_enter(&chart, &result));
        CHECK(!chart_enter(&chart, &result));
        shots++;
    } while (!result.lost);
    for (int i = 0; i < SHIPS; i++)
        CHECK(chart.sunk[i] && chart.sunk_at[i].place == fleet.ships[i].place);
    return shots;
}

static int lies(void)
{
    struct chart chart;
    struct shot_result lie = { .place = 0, .hit = true, .sunk = 0 };

    chart_clear(&chart);
    CHECK(!chart_enter(&chart, &lie));      /* one hit doesn't sink four */
    lie.sunk = SHIPS;
    CHECK(!chart_enter(&chart, &lie));
    lie.sunk = -1;
    lie.place = SEA_PLACES;
    CHECK(!chart_enter(&chart, &lie));
    return 0;
}

int main(void)
{
    const int games = 3000;
    int total = 0, worst = 0;

    srand(1);
    if (lies() < 0)
        return 1;
    for (int i = 0; i < games; i++)
    {
        int shots = play();
        if (shots < 0)
            return 1;
        total += shots;
        worst = shots > worst ? shots : worst;
    }
    printf("ok     broadside: %d games, %d.%d shots on average, %d at most\n",
           games, total / games, total * 10 / games % 10, worst);
    return 0;
}
