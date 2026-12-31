/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of Pong between two players, on two devices or on one. Plain C, no
 * drawing.
 *
 * Each player sees the own bat at the bottom. A ball's flight is a function
 * of time from where it was last struck, so nothing about it needs sending in
 * between. The player it flies towards decides whether it was hit, so that the
 * own bat never lags; the other one waits for that decision, with the ball at
 * the far edge if it takes long.
 */
#ifndef PONG_MODEL_H
#define PONG_MODEL_H

#include <stdbool.h>
#include <stdint.h>

/* The field in its own units, the same on every player */
#define PONG_WIDTH      1000
#define PONG_LENGTH     1300
#define PONG_BALL       22      /* radius */
#define PONG_BAT        180     /* width */
#define PONG_BAT_LINE   50      /* from the own edge to the bat's face */

enum pong_side { PONG_ME, PONG_THEM };

struct pong_strike
{
    int16_t x;                  /* where the ball was struck, 0..PONG_WIDTH */
    int16_t drift;              /* across, units a second, + is right */
    int16_t speed;              /* towards the other player, always > 0 */
};

struct pong
{
    int bat[2];                 /* centres, indexed by enum pong_side */
    int score[2];
    int points_to_win;
    int first_speed;

    struct pong_strike strike;
    enum pong_side striker;
    long struck_at;             /* ms */
    bool flying;                /* else waiting for a serve */
    enum pong_side server;
};

enum pong_result { PONG_NOTHING, PONG_HIT, PONG_MISSED };

void pong_start(struct pong *pong, bool i_serve, int points, int speed);
void pong_move_bat(struct pong *pong, enum pong_side side, int center);

/* I serve: fills in what the other side has to know */
struct pong_strike pong_serve(struct pong *pong, long now, int random);
/* Has the ball reached that side's bat? For my PONG_HIT, pong->strike is to be
 * sent; the other side's is asked about only if it is on this device too. */
enum pong_result pong_update(struct pong *pong, enum pong_side side, long now);
/* The other player struck the ball `ago` ms before now, as they see it */
void pong_they_struck(struct pong *pong, struct pong_strike strike, long now,
                      int ago);
/* `loser` did not reach the ball: the score, and they serve next */
void pong_point_lost(struct pong *pong, enum pong_side loser);
bool pong_is_over(const struct pong *pong);

/* Where the ball is as I see it: y is 0 at the far edge */
void pong_ball(const struct pong *pong, long now, int *x, int *y);

/* The computer moves the other bat, `skill` in units a second */
void pong_move_computer(struct pong *pong, long now, int elapsed_ms,
                        int skill);

#endif /* PONG_MODEL_H */
