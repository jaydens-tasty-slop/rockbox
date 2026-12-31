/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pong_model.h"

#define FLIGHT_LENGTH   (PONG_LENGTH - 2 * (PONG_BAT_LINE + PONG_BALL))
#define FASTER_PERCENT  4               /* with every hit */
#define SPEED_MAX       2600
#define EDGE_DRIFT      900             /* from the bat's very edge */

static int limit(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

void pong_start(struct pong *pong, bool i_serve, int points, int speed)
{
    *pong = (struct pong) {
        .bat = { PONG_WIDTH / 2, PONG_WIDTH / 2 },
        .points_to_win = points,
        .first_speed = speed,
        .server = i_serve ? PONG_ME : PONG_THEM,
    };
}

void pong_move_bat(struct pong *pong, enum pong_side side, int center)
{
    pong->bat[side] = limit(center, PONG_BAT / 2, PONG_WIDTH - PONG_BAT / 2);
}

/* ---- The flight ---- */

static int flight_ms(const struct pong *pong)
{
    return FLIGHT_LENGTH * 1000 / pong->strike.speed;
}

/* Across the field after `ms`, turned back at the walls */
static int across(const struct pong_strike *strike, long ms)
{
    const int room = PONG_WIDTH - 2 * PONG_BALL;
    long x = strike->x - PONG_BALL + (long)strike->drift * ms / 1000;

    x %= 2 * room;
    if (x < 0)
        x += 2 * room;
    if (x > room)
        x = 2 * room - x;
    return x + PONG_BALL;
}

void pong_ball(const struct pong *pong, long now, int *x, int *y)
{
    long ms = now - pong->struck_at;
    int gone;

    if (!pong->flying)
    {
        *x = pong->bat[pong->server];
        gone = 0;
    }
    else
    {
        /* past the bat it is out of my hands: let it wait there */
        ms = limit(ms, 0, flight_ms(pong));
        *x = across(&pong->strike, ms);
        gone = pong->strike.speed * ms / 1000;
    }
    *y = PONG_BAT_LINE + PONG_BALL + gone;
    if ((pong->flying ? pong->striker : pong->server) == PONG_ME)
        *y = PONG_LENGTH - *y;
}

/* ---- Striking ---- */

static void launch(struct pong *pong, enum pong_side striker,
                   struct pong_strike strike, long now)
{
    pong->strike = strike;
    pong->striker = striker;
    pong->struck_at = now;
    pong->flying = true;
}

struct pong_strike pong_serve(struct pong *pong, long now, int random)
{
    struct pong_strike strike = {
        .x = pong->bat[pong->server],
        .drift = random % 601 - 300,
        .speed = pong->first_speed,
    };

    launch(pong, pong->server, strike, now);
    return strike;
}

/* The ball flies back: the further from the bat's middle, the more slanted */
static struct pong_strike returned(const struct pong *pong, int x, int bat)
{
    int off = (x - bat) * EDGE_DRIFT / (PONG_BAT / 2 + PONG_BALL);
    int speed = pong->strike.speed * (100 + FASTER_PERCENT) / 100;

    return (struct pong_strike) {
        .x = x, .drift = off, .speed = limit(speed, 1, SPEED_MAX),
    };
}

enum pong_result pong_update(struct pong *pong, enum pong_side side, long now)
{
    int x;

    if (!pong->flying || pong->striker == side
        || now - pong->struck_at < flight_ms(pong))
        return PONG_NOTHING;
    x = across(&pong->strike, flight_ms(pong));
    if (x < pong->bat[side] - PONG_BAT / 2 - PONG_BALL
        || x > pong->bat[side] + PONG_BAT / 2 + PONG_BALL)
        return PONG_MISSED;
    launch(pong, side, returned(pong, x, pong->bat[side]), now);
    return PONG_HIT;
}

/* Their left is my right */
void pong_they_struck(struct pong *pong, struct pong_strike strike, long now,
                      int ago)
{
    strike.x = PONG_WIDTH - limit(strike.x, PONG_BALL, PONG_WIDTH - PONG_BALL);
    strike.drift = -limit(strike.drift, -2 * EDGE_DRIFT, 2 * EDGE_DRIFT);
    strike.speed = limit(strike.speed, 100, SPEED_MAX);
    launch(pong, PONG_THEM, strike, now - limit(ago, 0, 300));
}

void pong_point_lost(struct pong *pong, enum pong_side loser)
{
    pong->score[loser == PONG_ME ? PONG_THEM : PONG_ME]++;
    pong->server = loser;
    pong->flying = false;
}

bool pong_is_over(const struct pong *pong)
{
    return pong->score[PONG_ME] >= pong->points_to_win
        || pong->score[PONG_THEM] >= pong->points_to_win;
}

/* ---- The computer ---- */

void pong_move_computer(struct pong *pong, long now, int elapsed_ms, int skill)
{
    int target = PONG_WIDTH / 2, x, y;
    int step = skill * elapsed_ms / 1000;

    if (pong->flying && pong->striker == PONG_ME)
    {
        pong_ball(pong, now, &x, &y);
        target = x;
    }
    target = limit(target, pong->bat[PONG_THEM] - step,
                   pong->bat[PONG_THEM] + step);
    pong_move_bat(pong, PONG_THEM, target);
}
