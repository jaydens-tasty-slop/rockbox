/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Every click of ten minutes is at the frame nearest to its time, at every
 * tempo, with every meter and with everything that is heard between beats. */
#include "../../testing/check.h"
#include "../rhythm.h"
#include "output.h"

#define TEN_MINUTES 600
#define FIRST_BEAT  0.020       /* seconds after the start */
/* Half a frame, and a little for the beats' rounding, which adds up */
#define NEAREST     0.6

/* When the notes of a beat are heard, as parts of it */
static const struct division_times {
    enum division division;
    int count;
    double times[4];
} divisions[] = {
    { DIVISION_NONE,  1, { 0 } },
    { DIVISION_TWO,   2, { 0, 1 / 2.0 } },
    { DIVISION_THREE, 3, { 0, 1 / 3.0, 2 / 3.0 } },
    { DIVISION_FOUR,  4, { 0, 1 / 4.0, 2 / 4.0, 3 / 4.0 } },
    { DIVISION_SWING, 2, { 0, 2 / 3.0 } },
};

static const char *place(int tempo, const struct division_times *division,
                         unsigned rate)
{
    static char text[80];

    snprintf(text, sizeof(text), "worst click, tempo %d, division %d, %u Hz",
             tempo, division->division, rate);
    return text;
}

/* How far the click that is the furthest from its time is from it */
static double worst_error(double frames_a_beat, double first,
                          const struct division_times *division)
{
    double worst = 0;

    for (int i = 0; i < click_count; i++) {
        double in_beat = division->times[i % division->count];
        double beats = i / division->count + in_beat;
        double error = clicks[i].frame - (first + beats * frames_a_beat);
        worst = fmax(worst, fabs(error));
    }
    return worst;
}

static void check_ten_minutes(int tempo, const struct division_times *division,
                              unsigned rate)
{
    double frames_a_beat = rate * 60.0 / tempo;

    output_reset(rate);
    beat_by_hand(4, 4, division->division, "Xxxx", tempo);
    engine_play();
    output_play(TEN_MINUTES);
    check_number(worst_error(frames_a_beat, rate * FIRST_BEAT, division), 0,
                 NEAREST, __FILE__, __LINE__, place(tempo, division, rate));
    CHECK_NEAR(click_count, 10 * tempo * division->count, division->count);
}

static void test_every_tempo(void)
{
    for (int tempo = LOWEST_TEMPO; tempo <= HIGHEST_TEMPO; tempo++)
        check_ten_minutes(tempo, &divisions[tempo % 5], 44100);
}

static void test_every_division(void)
{
    static const int tempos[] = { 10, 61, 120, 133, 217, 400 };
    static const unsigned rates[] = { 22050, 44100, 48000 };

    for (int i = 0; i < 6 * 5 * 3; i++)
        check_ten_minutes(tempos[i % 6], &divisions[i / 6 % 5],
                          rates[i / 30]);
}

/* ---- the bar ---- */

/* The kinds of click that are heard, as letters: Accent, normal, division */
static const char *heard_pattern(int count)
{
    static char text[100];

    for (int i = 0; i < count; i++)
        text[i] = "Xx-"[clicks[i].kind];
    text[count] = '\0';
    return text;
}

static void test_usual_accents(void)
{
    static const struct { int beats, unit; const char *two_bars; } meters[] = {
        { 1, 4, "XX" }, { 2, 4, "XxXx" }, { 3, 4, "XxxXxx" },
        { 4, 4, "XxxxXxxx" }, { 5, 4, "XxxxxXxxxx" },
        { 6, 4, "XxxxxxXxxxxx" }, { 3, 8, "XxxXxx" },
        { 6, 8, "XxxXxxXxxXxx" }, { 7, 8, "XxxxxxxXxxxxxx" },
        { 9, 8, "XxxXxxXxxXxxXxxXxx" }, { 12, 16, "XxxXxxXxxXxxXxxXxxXxxXxx" },
    };
    struct rhythm rhythm;

    for (unsigned i = 0; i < ARRAYLEN(meters); i++) {
        rhythm_set_defaults(&rhythm);
        rhythm_set_meter(&rhythm, meters[i].beats, meters[i].unit);
        CHECK(rhythm_is_valid(&rhythm));
        output_reset(44100);
        beat_by_hand(rhythm.beats, rhythm.unit, DIVISION_NONE, rhythm.pattern,
                     120);
        engine_play();
        output_play(20);
        CHECK_TEXT(heard_pattern(2 * meters[i].beats), meters[i].two_bars);
        /* a beat is what the tempo counts, whatever note it is */
        CHECK_NUMBER(clicks[1].frame - clicks[0].frame, 22050);
    }
}

static void test_silent_beats(void)
{
    output_reset(44100);
    beat_by_hand(4, 4, DIVISION_NONE, "X.x.", 60);
    engine_play();
    output_play(12);
    CHECK_TEXT(heard_pattern(4), "XxXx");
    CHECK_NUMBER(clicks[1].frame - clicks[0].frame, 2 * 44100);
}

static void test_divisions_belong_to_their_beat(void)
{
    output_reset(44100);
    beat_by_hand(3, 4, DIVISION_TWO, "X.x", 60);
    engine_play();
    output_play(6);
    CHECK_TEXT(heard_pattern(8), "X-x-X-x-");
}

int main(void)
{
    test_every_tempo();
    test_every_division();
    test_usual_accents();
    test_silent_beats();
    test_divisions_belong_to_their_beat();
    return check_result();
}
