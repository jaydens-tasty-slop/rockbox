/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The clicks themselves: each begins at once, dies away, and is never louder
 * than the output can be. */
#include <stdlib.h>
#include "../../testing/check.h"
#include "../click.h"

#define LONGEST (48000 * 7 / 10)

static int16_t frames[LONGEST][2];

static int loudest(int from, int to)
{
    int most = 0;

    for (int i = from; i < to; i++) {
        most = fmax(most, abs(frames[i][0]));
        CHECK(frames[i][0] == frames[i][1]);
    }
    return most;
}

static void check_click(enum click_sound sound, enum click_kind kind,
                        unsigned rate, int gain)
{
    click_prepare(sound, rate);
    click_start(kind, gain);
    click_render(&frames[0][0], LONGEST);
    int start = loudest(0, rate / 1000);        /* one ms */
    CHECK(start > 2000);
    CHECK(loudest(rate / 2, LONGEST) < start / 50);
}

static void test_every_click(void)
{
    static const unsigned rates[] = { 44100, 48000 };

    for (int i = 0; i < SOUND_COUNT * CLICK_KINDS * 2 * 2; i++)
        check_click(i / 12, i % 3, rates[i / 3 % 2], i / 6 % 2 ? 1024 : 256);
}

/* Beats are told apart by their loudness, not by their pitch only */
static void test_accents_are_louder(void)
{
    for (int sound = 0; sound < SOUND_COUNT; sound++) {
        int loudness[CLICK_KINDS];
        click_prepare(sound, 44100);
        for (int kind = 0; kind < CLICK_KINDS; kind++) {
            click_start(kind, 256);
            click_render(&frames[0][0], 4410);
            loudness[kind] = loudest(0, 4410);
        }
        CHECK(loudness[CLICK_ACCENT] > loudness[CLICK_NORMAL]);
        CHECK(loudness[CLICK_NORMAL] > loudness[CLICK_DIVISION]);
    }
}

/* An accented beep has 1568 periods a second */
static void test_beep_has_its_pitch(void)
{
    int periods = 0;

    click_prepare(SOUND_BEEP, 44100);
    click_start(CLICK_ACCENT, 256);
    click_render(&frames[0][0], 4410);
    for (int i = 1; i < 4410; i++)
        periods += frames[i - 1][0] < 0 && frames[i][0] >= 0;
    CHECK_NEAR(periods, 157, 1);
}

static void test_silence(void)
{
    click_prepare(SOUND_WOOD, 44100);
    click_start(CLICK_NORMAL, 0);
    click_render(&frames[0][0], 4410);
    CHECK_NUMBER(loudest(0, 4410), 0);
}

int main(void)
{
    test_every_click();
    test_accents_are_louder();
    test_beep_has_its_pitch();
    test_silence();
    return check_result();
}
