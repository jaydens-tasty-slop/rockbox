/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Each voice says all of a phrase, as high and as fast as it should. The
 * phrase is a vowel at 200 Hz. */
#include "../../testing/check.h"
#include "../voices.h"
#include "made_sounds.h"

#define RECORDED_RATE 22050
#define LONGEST       (15 * RECORDED_RATE)

static int16_t recorded[LONGEST], spoken[20 * 48000];
static struct speech speech;

/* only voice_for_phrase() uses it */
static int next_random;
static int get_random(void) { return next_random++; }
static const struct test_api api = { .rand = get_random };
const struct test_api *rb = &api;

/* `count` samples, at a pitch that may change in the middle */
static struct recording record(int count, double first_hertz,
                               double second_hertz, double peak)
{
    struct recording recording = {
        .samples = recorded, .count = count, .rate = RECORDED_RATE,
        .peak = peak, .gain = 256,
    };

    for (int i = 0; i < count; i++)
        recorded[i] = vowel(i < count / 2 ? first_hertz : second_hertz,
                            i / (double)RECORDED_RATE, peak);
    return recording;
}

/* Says it as the sound output asks for it; returns how many samples */
static int say(const struct recording *recording, enum voice voice, int rate)
{
    int count = 0, got;

    speech_start(&speech, recording, voice, rate);
    do {
        CHECK(count + 256 <= (int)ARRAYLEN(spoken));
        got = speech_read(&speech, spoken + count, 256);
        count += got;
    } while (got == 256);
    CHECK_NUMBER(speech_read(&speech, spoken + count, 256), 0);
    return count;
}

/* ---- every voice ---- */

static const struct sound_of_voice {
    enum voice voice;
    double hertz;               /* 0: not one pitch */
    double seconds;             /* for one second */
    bool several;               /* speak it */
} sounds[] = {
    { VOICE_SQUEAKY, 336, 1 / 1.22, false },
    { VOICE_GIANT, 124, 1 / 0.86, false },
    { VOICE_ROBOT, 0, 1, false },
    { VOICE_WOBBLY, 0, 1 / 0.92, false },
    { VOICE_REVERSE, 280, 1 / 1.05, false },
    { VOICE_CAVE, 176, 1.48 / 0.95, true },
    { VOICE_TRIO, 0, 1.05 / 1.08, true },
};

static void check_voice(const struct sound_of_voice *sound, int rate)
{
    struct recording recording = record(RECORDED_RATE, 200, 200, 20000);
    int count = say(&recording, sound->voice, rate);
    int16_t *middle = spoken + rate / 4;

    CHECK_NEAR((double)count / rate, sound->seconds, 0.03);
    if (sound->hertz)
        CHECK_NEAR(pitch_of(middle, rate / 4, rate), sound->hertz,
                   sound->hertz * 0.03);
    /* no holes, and as loud as the phrase if only one speaks */
    for (int part = 0; part < 5; part++) {
        double loudness = mean_loudness(middle + part * rate / 10, rate / 10) /
                          mean_loudness(recorded, RECORDED_RATE);
        CHECK(loudness > (sound->several ? 0.45 : 0.85) && loudness < 1.1);
    }
}

static void test_every_voice(void)
{
    for (unsigned i = 0; i < ARRAYLEN(sounds); i++) {
        check_voice(&sounds[i], 44100);
        check_voice(&sounds[i], 48000);
    }
}

/* It wobbles around 270 Hz, by a quarter of that, five times a second */
static void test_wobbly_goes_up_and_down(void)
{
    struct recording recording = record(RECORDED_RATE, 200, 200, 20000);
    double lowest = 1000, highest = 0;

    say(&recording, VOICE_WOBBLY, 44100);
    for (int i = 2; i < 20; i++) {
        double pitch = pitch_of(spoken + i * 1764, 1764, 44100);
        lowest = fmin(lowest, pitch);
        highest = fmax(highest, pitch);
    }
    CHECK_NEAR(lowest, 270 * 0.76, 15);
    CHECK_NEAR(highest, 270 * 1.24, 20);
}

static void test_reverse_begins_at_the_end(void)
{
    struct recording recording = record(2 * RECORDED_RATE, 120, 220, 20000);

    say(&recording, VOICE_REVERSE, 44100);
    CHECK_NEAR(pitch_of(spoken + 11025, 11025, 44100), 220 * 1.4, 10);
    CHECK_NEAR(pitch_of(spoken + 60000, 11025, 44100), 120 * 1.4, 5);
}

/* ---- edges ---- */

static void test_loudest_phrase(void)
{
    for (int voice = 0; voice < VOICE_MIXED; voice++) {
        struct recording recording = record(RECORDED_RATE, 200, 200, 32000);
        for (int i = 0; i < recording.count; i++)
            recorded[i] = recorded[i] > 0 ? INT16_MAX : INT16_MIN;
        int count = say(&recording, voice, 44100);
        CHECK(peak_of(spoken, count) <= 32000);
    }
}

static void test_very_short_phrases(void)
{
    for (int count = 0; count < 600; count += 7)
        for (int voice = 0; voice < VOICE_MIXED; voice++) {
            struct recording recording = record(count, 200, 200, 20000);
            CHECK(say(&recording, voice, 44100) < 44100);
        }
}

static void test_longest_phrase(void)
{
    for (int voice = 0; voice < VOICE_MIXED; voice++) {
        struct recording recording = record(LONGEST, 200, 200, 20000);
        int count = say(&recording, voice, 44100);
        CHECK(count > 12 * 44100);
        CHECK(mean_loudness(spoken + count - 44100, 22050) > 3000);
    }
}

static void test_silence_stays_silent(void)
{
    struct recording recording = record(RECORDED_RATE, 200, 200, 0);

    recording.gain = 12 * 256;
    for (int voice = 0; voice < VOICE_MIXED; voice++)
        CHECK_NUMBER(peak_of(spoken, say(&recording, voice, 44100)), 0);
}

static void test_mixed_is_each_of_them(void)
{
    int used[VOICES] = { 0 };

    for (int i = 0; i < 70; i++)
        used[voice_for_phrase(VOICE_MIXED)]++;
    for (int voice = 0; voice < VOICE_MIXED; voice++)
        CHECK_NUMBER(used[voice], 10);
    CHECK_NUMBER(voice_for_phrase(VOICE_CAVE), VOICE_CAVE);
}

int main(void)
{
    test_every_voice();
    test_wobbly_goes_up_and_down();
    test_reverse_begins_at_the_end();
    test_loudest_phrase();
    test_very_short_phrases();
    test_longest_phrase();
    test_silence_stays_silent();
    test_mixed_is_each_of_them();
    return check_result();
}
