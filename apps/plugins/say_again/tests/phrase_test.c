/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What counts as a phrase, and what is kept of it. Sound comes in blocks of
 * 23 ms: 43 of them are a second. */
#include "../../testing/check.h"
#include "../phrase.h"
#include "made_sounds.h"

#define RATE    22050
#define SECONDS * 43
#define ROOM    (20 * RATE)     /* samples: more than the longest phrase */
#define LONGEST (15 * RATE)

static int16_t *memory;
static int samples_heard;       /* since start() */
static int phrases;             /* complete ones */

/* The memory is exactly as large as it says, so nothing can be written after
 * it without the test noticing */
static void start_with_memory(enum sensitivity sensitivity, int room)
{
    free(memory);
    memory = malloc(room * sizeof(int16_t));
    phrase_set_sensitivity(sensitivity);
    phrase_init(memory, room, RATE);
    samples_heard = phrases = 0;
}

static void start(void)
{
    start_with_memory(HEARS_NORMAL, ROOM);
}

/* A voice at 200 Hz with this mean loudness, over the hiss of a room */
static enum hearing hear(int blocks, double voice, double room)
{
    enum hearing hearing = HEARING_NOTHING;
    int16_t block[PHRASE_BLOCK];

    for (; blocks > 0; blocks--) {
        for (int i = 0; i < PHRASE_BLOCK; i++, samples_heard++)
            block[i] = lrint(vowel(200, samples_heard / (double)RATE,
                                   voice / 0.42) + hiss(2 * room));
        hearing = phrase_hear(block);
        phrases += hearing == HEARING_COMPLETE;
    }
    return hearing;
}

/* ---- what is none ---- */

static void test_silence(void)
{
    start();
    CHECK_NUMBER(hear(600 SECONDS, 0, 0), HEARING_NOTHING);
    CHECK(!phrase_last());
    CHECK_NUMBER(phrase_loudness(), 0);
}

static void test_quiet_room(void)
{
    start();
    CHECK_NUMBER(hear(600 SECONDS, 0, 30), HEARING_NOTHING);
    CHECK(!phrase_last());
}

static void test_click(void)
{
    start();
    hear(2 SECONDS, 0, 10);
    for (int i = 0; i < 20; i++) {
        CHECK_NUMBER(hear(2, 5000, 10), HEARING_NOTHING);
        hear(10, 0, 10);
    }
    CHECK_NUMBER(phrases, 0);
}

/* A fan is taken for speech at first, once, and is the room from then on */
static void test_fan_that_starts(void)
{
    start();
    hear(5 SECONDS, 0, 20);
    hear(20 SECONDS, 0, 500);
    int before = phrases;
    CHECK(before <= 1);
    hear(300 SECONDS, 0, 500);
    CHECK_NUMBER(phrases, before);
    CHECK_NUMBER(hear(1 SECONDS, 3000, 500), HEARING_SPEECH);
    hear(2 SECONDS, 0, 500);
    CHECK_NUMBER(phrases, before + 1);
}

/* ---- what is one ---- */

static void test_phrase(void)
{
    start();
    hear(2 SECONDS, 0, 10);
    CHECK_NUMBER(hear(2, 2000, 10), HEARING_NOTHING);
    CHECK_NUMBER(hear(1, 2000, 10), HEARING_SPEECH);
    hear(40, 2000, 10);
    CHECK(!phrase_last());
    CHECK_NUMBER(hear(29, 0, 10), HEARING_SPEECH);
    CHECK_NUMBER(hear(1, 0, 10), HEARING_COMPLETE);
    /* 6 blocks from before it, the 43 of it and 6 after it */
    CHECK_NUMBER(phrase_last()->count, (6 + 43 + 6) * PHRASE_BLOCK);
    CHECK_NUMBER(phrase_last()->rate, RATE);
}

/* The samples are the ones that were heard, in their order */
static void test_nothing_is_lost(void)
{
    int16_t block[PHRASE_BLOCK];
    int value = 0, wrong = 0;

    start();
    for (int i = 0; i < 100; i++) {
        for (int j = 0; j < PHRASE_BLOCK; j++)
            block[j] = i >= 20 && i < 60 ? 5000 + value++ : 0;
        phrase_hear(block);
    }
    const int16_t *speech = phrase_last()->samples + 6 * PHRASE_BLOCK;
    for (int i = 0; i < value; i++)
        wrong += speech[i] != 5000 + i;
    CHECK_NUMBER(value, 40 * PHRASE_BLOCK);
    CHECK_NUMBER(wrong, 0);
    CHECK_NUMBER(speech[value], 0);
}

static void test_pause_for_breath(void)
{
    start();
    hear(1 SECONDS, 0, 10);
    hear(1 SECONDS, 2000, 10);
    hear(25, 0, 10);
    CHECK_NUMBER(hear(1 SECONDS, 2000, 10), HEARING_SPEECH);
    hear(1 SECONDS, 0, 10);
    CHECK_NUMBER(phrases, 1);
    CHECK_NUMBER(phrase_last()->count, (6 + 43 + 25 + 43 + 6) * PHRASE_BLOCK);
}

/* ---- too long, too loud, too quiet ---- */

/* Four syllables a second, without a breath */
static void talk_until_it_is_enough(void)
{
    for (int i = 0; phrases == 0 && i < 60 SECONDS; i++)
        hear(1, i % 11 < 8 ? 2000 : 0, 10);
}

static void test_talks_for_a_minute(void)
{
    start();
    hear(1 SECONDS, 0, 10);
    talk_until_it_is_enough();
    CHECK_NEAR(phrase_last()->count, LONGEST, PHRASE_BLOCK);
    CHECK(phrase_last()->count <= LONGEST);
}

static void test_little_memory(void)
{
    const int room = 2 * RATE + 100;

    start_with_memory(HEARS_NORMAL, room);
    hear(1 SECONDS, 0, 10);
    talk_until_it_is_enough();
    CHECK(phrase_last()->count > RATE && phrase_last()->count <= room);
}

static void test_as_loud_as_can_be(void)
{
    int16_t block[PHRASE_BLOCK];

    start();
    for (int i = 0; i < 43; i++) {
        for (int j = 0; j < PHRASE_BLOCK; j++)
            block[j] = j / 50 % 2 ? INT16_MAX : INT16_MIN;
        phrase_hear(block);
        CHECK(phrase_loudness() == 100);
    }
    CHECK_NUMBER(hear(1 SECONDS, 0, 10), HEARING_NOTHING);
    CHECK_NUMBER(phrases, 1);
    CHECK_NUMBER(phrase_last()->peak, 32768);
    CHECK_NEAR(phrase_last()->peak * phrase_last()->gain / 256, 26000, 130);
}

static void test_quiet_voice_is_made_louder(void)
{
    start();
    hear(1 SECONDS, 0, 5);
    hear(1 SECONDS, 1500, 5);
    hear(1 SECONDS, 0, 5);
    CHECK_NEAR(phrase_last()->peak * phrase_last()->gain / 256, 26000, 130);
    start_with_memory(HEARS_MUCH, ROOM);
    hear(1 SECONDS, 0, 5);
    hear(1 SECONDS, 60, 5);
    hear(1 SECONDS, 0, 5);
    CHECK_NUMBER(phrase_last()->gain, 12 * 256);    /* not without end */
}

static bool is_heard(enum sensitivity sensitivity, double loudness)
{
    start_with_memory(sensitivity, ROOM);
    hear(3 SECONDS, 0, 5);
    hear(1 SECONDS, loudness, 5);
    hear(1 SECONDS, 0, 5);
    return phrases > 0;
}

static void test_sensitivities(void)
{
    CHECK(is_heard(HEARS_MUCH, 50));
    CHECK(!is_heard(HEARS_NORMAL, 50));
    CHECK(is_heard(HEARS_NORMAL, 200));
    CHECK(!is_heard(HEARS_LITTLE, 200));
    CHECK(is_heard(HEARS_LITTLE, 1000));
}

/* ---- one after the other ---- */

static void test_last_phrase_stays_until_the_next_begins(void)
{
    start();
    hear(1 SECONDS, 0, 10);
    hear(1 SECONDS, 2000, 10);
    hear(1 SECONDS, 0, 10);
    int count = phrase_last()->count;
    phrase_wait();
    hear(10 SECONDS, 0, 10);
    CHECK_NUMBER(phrase_last()->count, count);
    hear(5, 2000, 10);
    CHECK(!phrase_last());
}

/* Interrupted: nothing of it is in the next */
static void test_interrupted_phrase_is_forgotten(void)
{
    start();
    hear(1 SECONDS, 0, 10);
    hear(5 SECONDS, 2000, 10);
    phrase_wait();
    CHECK(!phrase_last());
    hear(20, 0, 10);
    CHECK_NUMBER(phrases, 0);
    hear(1 SECONDS, 2000, 10);
    hear(1 SECONDS, 0, 10);
    CHECK_NUMBER(phrase_last()->count, (6 + 43 + 6) * PHRASE_BLOCK);
}

static void test_edges_are_silent(void)
{
    start();
    hear(10, 2000, 10);                 /* it speaks from the first moment */
    hear(1 SECONDS, 0, 10);
    const struct recording *phrase = phrase_last();
    CHECK_NUMBER(phrase->samples[0], 0);
    CHECK_NUMBER(phrase->samples[phrase->count - 1], 0);
}

int main(void)
{
    test_silence();
    test_quiet_room();
    test_click();
    test_fan_that_starts();
    test_phrase();
    test_nothing_is_lost();
    test_pause_for_breath();
    test_talks_for_a_minute();
    test_little_memory();
    test_as_loud_as_can_be();
    test_quiet_voice_is_made_louder();
    test_sensitivities();
    test_last_phrase_stays_until_the_next_begins();
    test_interrupted_phrase_is_forgotten();
    test_edges_are_silent();
    free(memory);
    return check_result();
}
