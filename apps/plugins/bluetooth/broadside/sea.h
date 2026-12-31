/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of Broadside, a sea battle. Plain C, no drawing.
 *
 * A player knows the own sea (struct fleet) and of the other's only what the
 * shots showed (struct chart). A place is column + row * SEA_SIZE. */
#ifndef BROADSIDE_SEA_H
#define BROADSIDE_SEA_H

#include <stdbool.h>
#include <stdint.h>

#define SEA_SIZE    8           /* squares a finger can hit */
#define SEA_PLACES  (SEA_SIZE * SEA_SIZE)
#define SHIPS       5

extern const uint8_t ship_lengths[SHIPS];

struct ship
{
    uint8_t place;              /* its top or left end */
    bool upright;
};

struct fleet
{
    struct ship ships[SHIPS];
    bool shot[SEA_PLACES];      /* where the other one has fired */
};

enum chart_mark { CHART_UNKNOWN, CHART_MISS, CHART_HIT, CHART_SUNK };

struct chart
{
    uint8_t marks[SEA_PLACES];
    struct ship sunk_at[SHIPS];
    bool sunk[SHIPS];
};

/* The squares of a ship: its i-th, 0 being `place` */
int ship_square(struct ship ship, int i);

/* ---- The own sea ---- */
/* Whole in the sea and on no other ship; ships may touch */
bool fleet_ship_fits(const struct fleet *fleet, int index, struct ship ship);
/* A random fleet, nothing shot. `random` as rand(): 0 or more. */
void fleet_place(struct fleet *fleet, int (*random)(void));
/* The ship on that square, or -1 */
int fleet_ship_at(const struct fleet *fleet, int place);
bool fleet_is_sunk(const struct fleet *fleet, int index);
bool fleet_is_lost(const struct fleet *fleet);

struct shot_result
{
    uint8_t place;
    bool hit;
    int8_t sunk;                /* the ship this one sank, or -1 */
    struct ship ship;           /* where that is */
    bool lost;                  /* the last one: the game is over */
};
/* The other player fires. false: not a place, or fired at before. */
bool fleet_take_shot(struct fleet *fleet, int place,
                     struct shot_result *result);

/* ---- What is known of the other sea ---- */
void chart_clear(struct chart *chart);
/* false: it can't be so; nothing changes */
bool chart_enter(struct chart *chart, const struct shot_result *result);
/* Where the computer fires: where most of the ships left could be, close to
 * hits first. -1 if everything is known. */
int chart_best_shot(const struct chart *chart, int (*random)(void));

#endif /* BROADSIDE_SEA_H */
