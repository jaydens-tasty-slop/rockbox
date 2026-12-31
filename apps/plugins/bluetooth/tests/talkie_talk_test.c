/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Who may talk when: the voice detection and the three modes */
#include "talkie_check.h"
#include "talk.h"

enum { NOISE = 40, SPEECH = 65, SECOND = 31 };

static struct talk talk;

static void begin(enum talk_mode mode)
{
    memset(&talk, 0, sizeof(talk));
    talk_set_mode(&talk, mode);
}

/* How many of the packets were sent */
static int run(int packets, struct talk_input input)
{
    int sent = 0;

    for (int i = 0; i < packets; i++)
        sent += talk_update(&talk, input);
    return sent;
}

static int quiet(int packets)
{
    return run(packets, (struct talk_input) { .decibels = NOISE });
}

static int speak(int packets)
{
    return run(packets, (struct talk_input) { .decibels = SPEECH });
}

static int hold(int packets, int level)
{
    return run(packets, (struct talk_input) { .decibels = level, .key = true });
}

static void test_loudness(void)
{
    int16_t samples[352];

    for (int i = 0; i < 352; i++)
        samples[i] = lrint(32767 * sin(2 * M_PI * i / 32));
    CHECK(abs(loudness(samples, 352) - 87) <= 1);
    for (int i = 0; i < 352; i++)
        samples[i] /= 100;
    CHECK(abs(loudness(samples, 352) - 47) <= 1);
    memset(samples, 0, sizeof(samples));
    CHECK(loudness(samples, 352) == 0 && loudness_percent(0) == 0);
    for (int i = 0; i < 352; i++)
        samples[i] = -32768;
    CHECK(loudness_percent(loudness(samples, 352)) == 100);
}

static void test_open(void)
{
    begin(TALK_OPEN);
    CHECK(quiet(3 * SECOND) == 0);
    CHECK(speak(1) == 0);                       /* a click */
    CHECK(quiet(SECOND) == 0);
    CHECK(speak(10) == 9);
    CHECK(quiet(5) == 5);                       /* between words */
    CHECK(speak(10) == 10);
    CHECK(quiet(3 * SECOND) < SECOND);
    /* a fan starts: it is noise after a while */
    run(20 * SECOND, (struct talk_input) { .decibels = NOISE + 15 });
    CHECK(run(SECOND, (struct talk_input) { .decibels = NOISE + 15 }) == 0);
    CHECK(speak(10) > 7);
    quiet(2 * SECOND);
    talk.muted = true;
    CHECK(speak(SECOND) == 0);
}

/* A minute of someone who speaks in sentences */
static void test_long_speech(void)
{
    int sent = 0;

    begin(TALK_OPEN);
    quiet(SECOND);
    for (int i = 0; i < 20; i++)
    {
        sent += speak(2 * SECOND);
        quiet(SECOND);
    }
    CHECK(sent >= 20 * (2 * SECOND - 2));
}

static void test_one_at_a_time(void)
{
    struct talk_input echo = { .decibels = SPEECH, .other_heard = true };

    begin(TALK_OPEN);
    quiet(SECOND);
    CHECK(run(2 * SECOND, echo) == 0);          /* the other one's voice */
    CHECK(speak(8) == 0);                       /* its echo */
    CHECK(speak(10) > 5);
    CHECK(run(10, echo) == 10);                 /* we began: we go on */
    echo.gives_way = true;
    CHECK(run(10, echo) == 0);                  /* both began */

    begin(TALK_HEADPHONES);
    quiet(SECOND);
    CHECK(run(SECOND, echo) == SECOND - 1);
}

static void test_push(void)
{
    begin(TALK_PUSH);
    CHECK(speak(SECOND) == 0);
    CHECK(hold(SECOND, NOISE) == SECOND);
    CHECK(speak(1) == 0);
    /* held for long: while it is down and no longer, through pauses too */
    CHECK(hold(20 * SECOND, SPEECH) == 20 * SECOND);
    CHECK(hold(10 * SECOND, NOISE) == 10 * SECOND);
    CHECK(speak(SECOND) == 0 && !talk.stays_on);
    CHECK(hold(SECOND, SPEECH) == SECOND);      /* and the next one */
    CHECK(speak(SECOND) == 0);
}

/* A short press talks until the next one, through pauses too */
static void test_short_press(void)
{
    begin(TALK_PUSH);
    quiet(SECOND);
    CHECK(hold(3, SPEECH) == 3);
    CHECK(speak(SECOND) == SECOND && talk.stays_on);
    CHECK(quiet(10 * SECOND) == 10 * SECOND);
    CHECK(hold(3, SPEECH) == 0 && !talk.stays_on);
    CHECK(speak(SECOND) == 0);
    /* the press that ends it, held for long, is no new talk either */
    CHECK(hold(3, SPEECH) == 3 && speak(SECOND) == SECOND);
    CHECK(hold(6 * SECOND, SPEECH) == 0);
    CHECK(speak(SECOND) == 0);
    CHECK(hold(SECOND, SPEECH) == SECOND && speak(1) == 0);
    /* a question on the screen, or another mode */
    hold(3, SPEECH);
    speak(1);
    talk_stop(&talk);
    CHECK(speak(SECOND) == 0);
}

int main(void)
{
    test_loudness();
    test_open();
    test_long_speech();
    test_one_at_a_time();
    test_push();
    test_short_press();
    printf("ok     talkie: voice detection, who may talk\n");
    return 0;
}
