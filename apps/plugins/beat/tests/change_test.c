/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is changed while it beats, and what disturbs it. All at 44100 frames a
 * second; the output takes them in chunks of 256, so a change comes up to that
 * much later than the test says. */
#include "../../testing/check.h"
#include "../tapping.h"
#include "output.h"

#define RATE  44100
#define CHUNK 256
#define FIRST 882               /* the first beat, after 20 ms */

static void start(int tempo)
{
    output_reset(RATE);
    beat_by_hand(4, 4, DIVISION_NONE, "Xxxx", tempo);
    engine_play();
}

static long last_click(void)
{
    return clicks[click_count - 1].frame;
}

/* ---- the tempo ---- */

static void test_faster_from_the_middle_of_a_beat(void)
{
    start(60);
    output_play(0.020 + 0.5);           /* half of the first beat is over */
    long changed = output_frame();
    engine_set_tempo(120);
    output_play(2);
    double left = 1 - (changed - FIRST) / 44100.0;
    CHECK_NEAR(clicks[1].frame, changed + left * 22050, 1);
    CHECK_NEAR(clicks[2].frame - clicks[1].frame, 22050, 1);
}

static void test_slower_from_the_middle_of_a_beat(void)
{
    start(240);
    output_play(0.020 + 0.125);
    long changed = output_frame();
    engine_set_tempo(10);
    output_play(20);
    double left = 1 - (changed - FIRST) / 11025.0;
    CHECK_NEAR(clicks[1].frame, changed + left * 264600, 60);
    CHECK_NEAR(clicks[2].frame - clicks[1].frame, 264600, 1);
}

static void test_no_beat_is_lost_while_the_tempo_is_dragged(void)
{
    double beats = 0;

    start(100);
    output_play(0.020);
    for (int i = 0; i < 1000; i++) {
        int tempo = 60 + i % 180;
        engine_set_tempo(tempo);
        long from = output_frame();
        output_play(0.03);
        beats += (output_frame() - from) / 44100.0 * tempo / 60;
    }
    CHECK_NEAR(click_count, beats, 1.5);
    CHECK_NUMBER(clicks[4].kind, CLICK_ACCENT);
    CHECK_NUMBER(clicks[40].kind, CLICK_ACCENT);
}

/* Each time rounds by a part of a frame: 2000 of them are below 2 ms */
static void test_same_tempo_again_moves_nothing(void)
{
    start(77);
    for (int i = 0; i < 2000; i++) {
        output_play(0.05);
        engine_set_tempo(77);
    }
    CHECK_NEAR(last_click(), FIRST + (click_count - 1) * 44100 * 60.0 / 77, 88);
}

/* ---- practice ---- */

static void test_practice(void)
{
    static const int tempos[] = { 100, 100, 107, 107, 114, 114, 120, 120, 120 };

    start(100);
    engine_sequence.practice = (struct practice){
        .active = true, .target = 120, .step = 7, .bars = 2,
    };
    output_play(25);
    for (int beat = 0; beat < 9 * 4; beat++)
        CHECK_NEAR(clicks[beat + 1].frame - clicks[beat].frame,
                   44100 * 60.0 / tempos[beat / 4], 1);
}

/* ---- tapping, as beat.c does it ---- */

static void tap(void)
{
    int tempo = tapping_add(*rb->current_tick);

    if (tempo)
        engine_set_tempo(tempo);
    engine_tap(tempo == 0);
}

static void pause_tapping(void)
{
    *rb->current_tick += 1000;
    tapping_given_up(*rb->current_tick);
}

/* Tap `count` times, `seconds` apart; each is heard at once, once */
static void check_taps_are_heard(int tempo_before, double seconds, int count)
{
    char what[80];

    pause_tapping();
    tapping_add(-1000);                 /* long ago */
    output_reset(RATE);
    beat_by_hand(4, 4, DIVISION_NONE, "Xxxx", tempo_before);
    for (int i = 0; i < count; i++) {
        tap();
        snprintf(what, sizeof(what), "clicks at tap %d, %g s apart, from %d",
                 i + 1, seconds, tempo_before);
        check_number(click_count, i + 1, 0, __FILE__, __LINE__, what);
        output_play(seconds);
    }
    output_play(4 * seconds);
    CHECK_NUMBER(clicks[0].kind, CLICK_ACCENT);
    CHECK_NUMBER(clicks[4].kind, CLICK_ACCENT);
    CHECK_NEAR((last_click() - clicks[count - 1].frame) /
               (click_count - count), seconds * RATE, 0.04 * seconds * RATE);
}

static void test_taps_are_beats(void)
{
    check_taps_are_heard(120, 0.5, 8);
    check_taps_are_heard(200, 0.5, 8);
    check_taps_are_heard(120, 1.5, 6);
    check_taps_are_heard(60, 0.4, 8);
    check_taps_are_heard(60, 0.3, 8);
    check_taps_are_heard(40, 0.25, 8);
    check_taps_are_heard(10, 0.5, 8);
}

/* The click came just before the finger: no second one */
static void test_tap_just_after_a_beat(void)
{
    start(120);
    output_play(0.020 + 0.5 + 0.05);
    CHECK_NUMBER(click_count, 2);
    engine_tap(false);
    long tapped = output_frame();
    CHECK_NUMBER(click_count, 2);
    output_play(0.6);
    CHECK_NUMBER(click_count, 3);
    CHECK_NEAR(clicks[2].frame, tapped + 22050, 1);
}

/* ---- disturbances ---- */

/* A key click takes the channel; the beats after it are where they would have
 * been, as near as the tick can tell */
static void test_another_sound_takes_the_channel(void)
{
    start(90);
    output_play(3);
    int before = click_count;
    output_take_channel(1.0);
    CHECK(engine_poll());
    output_play(5);
    CHECK_NEAR(clicks[before].frame, FIRST + (before + 1) * 29400.0, RATE / HZ);
    CHECK_NUMBER(clicks[before + 3].frame - clicks[before + 2].frame, 29400);
}

static void test_music_at_another_rate(void)
{
    start(90);
    output_play(60);
    int before = click_count;
    double beats = (output_frame() - FIRST) / 29400.0;
    long changed = output_frame();
    output_change_rate(48000);
    output_play(60);
    double left = before - beats;
    CHECK_NEAR(clicks[before].frame, changed + left * 32000, 1);
    CHECK_NUMBER(clicks[before + 1].frame - clicks[before].frame, 32000);
}

/* ---- the picture ---- */

static void test_picture_follows_the_ear(void)
{
    struct heard heard;

    start(60);
    CHECK(!engine_heard(&heard));
    output_play(0.020 + 2.5);
    CHECK(engine_heard(&heard));
    CHECK_NUMBER(heard.beat.at.beat, 2);
    CHECK_NUMBER(heard.beat.tempo, 60);
    CHECK_NUMBER(heard.milliseconds, 1000);
    CHECK_NEAR(heard.phase, PHASE_ONE / 2, 20);
    engine_stop();
    CHECK(!engine_heard(&heard));
}

int main(void)
{
    test_faster_from_the_middle_of_a_beat();
    test_slower_from_the_middle_of_a_beat();
    test_no_beat_is_lost_while_the_tempo_is_dragged();
    test_same_tempo_again_moves_nothing();
    test_practice();
    test_taps_are_beats();
    test_tap_just_after_a_beat();
    test_another_sound_takes_the_channel();
    test_music_at_another_rate();
    test_picture_follows_the_ear();
    return check_result();
}
