/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The tempo of taps, which come at hundredths of a second */
#include "../../testing/check.h"
#include "../tapping.h"

static long now = 5000;

/* Taps at a steady tempo; the last tap's answer */
static int tap_at(double tempo, int count)
{
    long start = now;
    int answer = 0;

    for (int i = 0; i < count; i++) {
        now = start + lround(i * 6000 / tempo);
        answer = tapping_add(now);
    }
    return answer;
}

static void pause_for(long ticks)
{
    now += ticks;
}

/* 9 taps are 8 beats: a hundredth in them is less than one in the tempo up to
 * 200, and less than two in it up to 300 */
static void test_steady_tempos(void)
{
    for (int tempo = 28; tempo <= 300; tempo++) {
        pause_for(300);
        CHECK_NEAR(tap_at(tempo, 9), tempo, tempo <= 200 ? 1 : 2);
    }
}

static void test_first_tap_has_no_tempo(void)
{
    pause_for(300);
    CHECK_NUMBER(tap_at(120, 1), 0);
    pause_for(50);
    CHECK_NUMBER(tapping_add(now), 120);
}

static void test_new_pace_starts_anew(void)
{
    pause_for(300);
    tap_at(60, 9);
    pause_for(50);
    CHECK_NUMBER(tapping_add(now), 120);        /* from two taps */
    pause_for(50);
    CHECK_NUMBER(tapping_add(now), 120);
}

static void test_uneven_taps_are_averaged(void)
{
    static const int gaps[] = { 52, 48, 51, 49, 47, 53, 50, 50 };
    int answer = 0;

    pause_for(300);
    tapping_add(now);
    for (int i = 0; i < 8; i++) {
        pause_for(gaps[i]);
        answer = tapping_add(now);
    }
    CHECK_NUMBER(answer, 120);
}

static void test_slowing_down_is_followed(void)
{
    int answer = 0;

    pause_for(300);
    tap_at(120, 9);
    for (int i = 0; i < 8; i++) {
        pause_for(60);
        answer = tapping_add(now);
    }
    CHECK_NUMBER(answer, 100);          /* of the last 8 beats only */
}

static void test_pause(void)
{
    pause_for(300);
    tap_at(120, 5);
    pause_for(221);
    CHECK_NUMBER(tapping_add(now), 0);
    CHECK(!tapping_given_up(now + 220));
    CHECK(tapping_given_up(now + 221));
    CHECK(!tapping_given_up(now + 1000));       /* only once */
}

static void test_two_taps_in_one_tick(void)
{
    pause_for(300);
    tapping_add(now);
    CHECK_NUMBER(tapping_add(now), 0);
}

int main(void)
{
    test_steady_tempos();
    test_first_tap_has_no_tempo();
    test_new_pace_starts_anew();
    test_uneven_taps_are_averaged();
    test_slowing_down_is_followed();
    test_pause();
    test_two_taps_in_one_tick();
    return check_result();
}
