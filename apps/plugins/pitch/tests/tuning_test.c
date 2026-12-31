/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Percent, semitones and the two ways of setting them */
#include <stdlib.h>
#include "../../testing/check.h"
#include "../player.h"
#include "player_stub.h"

/* ---- semitones ---- */

static void test_known_intervals(void)
{
    static const struct { int cents, pitch; } known[] = {
        { 1200, 20000 }, { 700, 14983 }, { 500, 13348 }, { 200, 11225 },
        { 100, 10595 }, { 50, 10293 }, { 1, 10006 }, { 0, 10000 },
        { -1, 9994 }, { -100, 9439 }, { -200, 8909 }, { -1200, 5000 },
    };

    for (int i = 0; i < 12; i++) {
        CHECK_NUMBER(pitch_from_cents(known[i].cents), known[i].pitch);
        CHECK_NUMBER(cents_from_pitch(known[i].pitch), known[i].cents);
    }
}

/* Never wrong by a hundredth of a percent, the player's smallest step */
static void test_every_cent(void)
{
    for (int cents = -1200; cents <= 1200; cents++) {
        CHECK_NEAR(pitch_from_cents(cents), 10000 * exp2(cents / 1200.0), 0.99);
        CHECK_NUMBER(cents_from_pitch(pitch_from_cents(cents)), cents);
    }
}

static void test_every_pitch(void)
{
    for (int pitch = 5000; pitch <= 20000; pitch++)
        CHECK_NEAR(cents_from_pitch(pitch), 1200 * log2(pitch / 10000.0), 0.7);
}

static void test_whole_steps(void)
{
    CHECK_NUMBER(whole_step(150, 100, 1), 200);
    CHECK_NUMBER(whole_step(150, 100, -1), 100);
    CHECK_NUMBER(whole_step(200, 100, -1), 100);
    CHECK_NUMBER(whole_step(-150, 100, 1), -100);
    CHECK_NUMBER(whole_step(-150, 100, -1), -200);
    CHECK_NUMBER(whole_step(0, 100, -1), -100);
    CHECK_NUMBER(whole_step(10590, 10, 1), 10600);
}

/* ---- together: as on a turntable ---- */

static void test_together(void)
{
    struct tuning tuning = { .speed = 10000, .pitch = 10000 };

    tuning_set_speed(&tuning, 12000);
    CHECK_NUMBER(tuning.pitch, 12000);
    CHECK_NUMBER(tuning_stretch(&tuning), 10000);
    tuning_set_pitch(&tuning, 20001);
    CHECK_NUMBER(tuning.speed, 20000);
    CHECK(tuning.at_limit);
    tuning_set_pitch(&tuning, 4999);
    CHECK_NUMBER(tuning.speed, 5000);
    CHECK(tuning.at_limit);
    tuning_set_pitch(&tuning, 5000);
    CHECK(!tuning.at_limit);
}

/* ---- apart ---- */

static void test_apart(void)
{
    struct tuning tuning = { .speed = 10000, .pitch = 10000, .apart = true };

    tuning_set_speed(&tuning, 8000);
    CHECK_NUMBER(tuning.pitch, 10000);
    CHECK_NUMBER(tuning_stretch(&tuning), 8000);
    tuning_set_pitch(&tuning, 12500);
    CHECK_NUMBER(tuning.speed, 8000);
    CHECK_NUMBER(tuning_stretch(&tuning), 6400);
    tuning_set_apart(&tuning, false);
    CHECK_NUMBER(tuning.speed, 12500);
}

/* The core stretches from 35 to 250 % */
static void test_limits_of_the_stretch(void)
{
    struct tuning tuning = { .speed = 10000, .pitch = 10000, .apart = true };

    tuning_set_speed(&tuning, 50000);
    CHECK_NUMBER(tuning.speed, 25000);
    CHECK(tuning.at_limit);
    tuning_set_speed(&tuning, 100);
    CHECK_NUMBER(tuning.speed, 3500);
    tuning_set_pitch(&tuning, 20000);           /* it would be 17.5 % */
    CHECK_NUMBER(tuning.pitch, 10000);
    CHECK(tuning.at_limit);
    tuning_set_pitch(&tuning, 5000);
    tuning_set_speed(&tuning, 100);
    CHECK_NUMBER(tuning.speed, 1750);
}

static struct tuning random_tuning(void)
{
    struct tuning tuning = { .speed = 10000, .pitch = 10000, .apart = true };

    tuning_set_pitch(&tuning, 5000 + rand() % 15001);
    tuning_set_speed(&tuning, rand() % 50000);
    tuning_set_pitch(&tuning, rand() % 25000);
    return tuning;
}

/* To the player and back: the speed may be rounded once, by a hundredth of a
 * percent, and never moves again */
static void test_player_keeps_it(void)
{
    player_reset(true);
    for (int i = 0; i < 100000; i++) {
        struct tuning tuning = random_tuning();
        player_set(&tuning);
        CHECK(player.pitch >= 5000 && player.pitch <= 20000);
        CHECK(player.stretch >= 3500 && player.stretch <= 25000);
        CHECK_NEAR((double)player.pitch * player.stretch / 10000, tuning.speed,
                   1.5);

        struct tuning kept = player_get();
        CHECK_NUMBER(kept.pitch, tuning.pitch);
        CHECK_NEAR(kept.speed, tuning.speed, 1);
        player_set(&kept);
        CHECK_NUMBER(player_get().speed, kept.speed);
    }
}

static void test_player_without_stretch(void)
{
    struct tuning tuning = { .speed = 9000, .pitch = 9000 };

    player_reset(false);
    player_set(&tuning);
    CHECK_NUMBER(player.pitch, 9000);
    CHECK_NUMBER(player.stretch, 10000);
    CHECK_NUMBER(player_get().speed, 9000);
    CHECK(!player_get().apart);
    player.has_no_memory = true;
    CHECK(!player_allow_stretch(true));
    player.has_no_memory = false;
    CHECK(player_allow_stretch(true));
    player.stretch = 8000;
    CHECK(player_get().apart);
    CHECK(player_allow_stretch(false));
    CHECK_NUMBER(player.stretch, 10000);
}

int main(void)
{
    test_known_intervals();
    test_every_cent();
    test_every_pitch();
    test_whole_steps();
    test_together();
    test_apart();
    test_limits_of_the_stretch();
    test_player_keeps_it();
    test_player_without_stretch();
    return check_result();
}
