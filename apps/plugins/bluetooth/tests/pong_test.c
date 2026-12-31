/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of Pong (pong_model.h) */
#include <stdio.h>
#include "../pong/pong_model.h"

static int failures;

#define CHECK(what) do { if (!(what)) { failures++; \
    printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #what); } } while (0)

enum { STEP_MS = 20, LONGEST_FLIGHT_MS = 3000 };

/* Until the ball is hit or missed on that side */
static enum pong_result fly_to(struct pong *pong, enum pong_side side,
                               long *now)
{
    for (int ms = 0; ms < LONGEST_FLIGHT_MS; ms += STEP_MS)
    {
        enum pong_result happened = pong_update(pong, side, *now);

        if (happened != PONG_NOTHING)
            return happened;
        *now += STEP_MS;
    }
    return PONG_NOTHING;
}

static void follow(struct pong *pong, enum pong_side side, long now)
{
    int x, y;

    pong_ball(pong, now + LONGEST_FLIGHT_MS, &x, &y);
    pong_move_bat(pong, side, x);
}

/* Two people on one device: both bats return the ball, by the same rules */
static void rally_on_one_device(void)
{
    struct pong pong;
    long now = 1000;

    pong_start(&pong, true, 5, 900);
    pong_serve(&pong, now, 150);
    for (int hits = 0; hits < 40; hits++)
    {
        enum pong_side side = hits % 2 ? PONG_ME : PONG_THEM;
        int speed = pong.strike.speed;

        CHECK(pong_update(&pong, 1 - side, now) == PONG_NOTHING);
        follow(&pong, side, now);
        CHECK(fly_to(&pong, side, &now) == PONG_HIT);
        CHECK(pong.striker == side);
        CHECK(pong.strike.speed >= speed);
    }
    CHECK(pong.score[PONG_ME] == 0 && pong.score[PONG_THEM] == 0);
}

static void miss(enum pong_side side)
{
    struct pong pong;
    long now = 0;
    int x, y;

    pong_start(&pong, side == PONG_THEM, 1, 900);
    pong_serve(&pong, now, 300);
    pong_ball(&pong, now + LONGEST_FLIGHT_MS, &x, &y);
    pong_move_bat(&pong, side, x < PONG_WIDTH / 2 ? PONG_WIDTH : 0);
    CHECK(fly_to(&pong, side, &now) == PONG_MISSED);
    pong_point_lost(&pong, side);
    CHECK(pong.score[side] == 0 && pong.score[1 - side] == 1);
    CHECK(pong.server == side && !pong.flying);
    CHECK(pong_is_over(&pong));
}

static void bats_stay_in_the_field(void)
{
    struct pong pong;

    pong_start(&pong, true, 5, 900);
    for (int side = PONG_ME; side <= PONG_THEM; side++)
    {
        pong_move_bat(&pong, side, -500);
        CHECK(pong.bat[side] == PONG_BAT / 2);
        pong_move_bat(&pong, side, 5000);
        CHECK(pong.bat[side] == PONG_WIDTH - PONG_BAT / 2);
    }
}

static void computer_goes_to_the_ball(void)
{
    struct pong pong;
    long now = 0;
    int x, y;

    pong_start(&pong, true, 5, 650);
    pong_serve(&pong, now, 0);
    for (; now < LONGEST_FLIGHT_MS; now += STEP_MS)
        pong_move_computer(&pong, now, STEP_MS, 2000);
    pong_ball(&pong, now, &x, &y);
    CHECK(pong_update(&pong, PONG_THEM, now) == PONG_HIT);
    CHECK(pong.strike.x == x);
}

int main(void)
{
    rally_on_one_device();
    miss(PONG_ME);
    miss(PONG_THEM);
    bats_stay_in_the_field();
    computer_goes_to_the_ball();
    printf("pong_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
