/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sounds of a known frequency, and the note and cents Tuner finds. The sounds
 * are made, and a frequency's cents worked out, in floating point. */
#include <stdlib.h>
#include "../../testing/check.h"
#include "../notes.h"
#include "../pitch.h"

#define PARTIALS 8
#define QUIETEST 60             /* a middle sensitivity */
#define LOWEST_NOTE  21         /* a piano's lowest A, 27.5 Hz */
#define HIGHEST_NOTE 96         /* the C of 2093 Hz */

struct instrument_sound {
    const char *name;
    int highest_note;           /* there is such a sound of */
    double partials[PARTIALS];  /* how strong each is, the note's own first */
};

static const struct instrument_sound sine = { "sine", HIGHEST_NOTE, { 1 } };
static const struct instrument_sound guitar = {
    "guitar", HIGHEST_NOTE, { 1, 0.7, 0.5, 0.35, 0.2, 0.12, 0.08, 0.05 } };
/* An "ah": its strongest partials are not the first. The highest is a
 * soprano's C. */
static const struct instrument_sound voice = {
    "voice", 84, { 0.6, 0.8, 1, 0.9, 0.5, 0.2, 0.1, 0.05 } };
/* A low string through a small microphone, which hardly hears the note itself */
static const struct instrument_sound small_microphone = {
    "small microphone", 76, { 0.1, 0.45, 0.33, 0.18, 0.1 } };

static int16_t samples[PITCH_HISTORY];

/* ---- making them ---- */

static double random_part(void)         /* -1..1 */
{
    return rand() / (RAND_MAX / 2.0) - 1;
}

static double instrument_sample(const struct instrument_sound *sound,
                                double periods)
{
    double sum = 0;

    for (int i = 0; i < PARTIALS; i++)
        sum += sound->partials[i] * sin(2 * M_PI * periods * (i + 1));
    return sum;
}

static double loudest(const struct instrument_sound *sound)
{
    double sum = 0;

    for (int i = 0; i < PARTIALS; i++)
        sum += sound->partials[i];
    return sum;
}

/* Its peaks reach `level` at most; noise on top, up to `noise` */
static void make_sound(const struct instrument_sound *sound, double hertz,
                       int rate, double level, double noise)
{
    double start = random_part();

    for (int i = 0; i < PITCH_HISTORY; i++)
        samples[i] = lrint(level / loudest(sound) *
                           instrument_sample(sound, start + i * hertz / rate) +
                           noise * random_part());
}

/* ---- what Tuner says ---- */

static struct pitch heard(int rate, int quietest)
{
    pitch_reset(rate);
    for (int i = 0; i < PITCH_HISTORY; i += 1024)
        pitch_feed(samples + i, 1024);
    return pitch_detect(quietest);
}

static double hertz_of(double note, double reference)
{
    return reference * pow(2, (note - 69) / 12);
}

/* How many cents Tuner is wrong by. `note` may lie between two. */
static double cents_wrong(const struct instrument_sound *sound, double note,
                          int rate, double noise)
{
    make_sound(sound, hertz_of(note, 440), rate, 8000, noise);
    struct pitch pitch = heard(rate, QUIETEST);
    if (!pitch.millihertz)
        return 9999;
    return pitch_from_millihertz(pitch.millihertz, 440) / 10.0 - note * 100;
}

/* ---- every note, right to a cent and a half ---- */

static void check_every_note(const struct instrument_sound *sound, int rate,
                             double noise)
{
    char what[80];

    for (double note = LOWEST_NOTE; note <= sound->highest_note; note += 0.23) {
        double wrong = cents_wrong(sound, note, rate, noise);
        snprintf(what, sizeof(what), "%s, note %.2f, %d Hz, noise %g",
                 sound->name, note, rate, noise);
        check_number(wrong, 0, 1.5, __FILE__, __LINE__, what);
    }
}

/* The players record at 44.1 kHz; one that can't may take 48 */
static void test_every_note(void)
{
    static const int rates[] = { 44100, 48000 };

    for (int i = 0; i < 2; i++) {
        check_every_note(&sine, rates[i], 0);
        check_every_note(&guitar, rates[i], 0);
        check_every_note(&voice, rates[i], 0);
        check_every_note(&small_microphone, rates[i], 0);
    }
}

/* Hiss 25 dB below the note, which a room and a small microphone have */
static void test_notes_with_noise(void)
{
    check_every_note(&sine, 44100, 300);
    check_every_note(&guitar, 44100, 300);
    check_every_note(&voice, 44100, 300);
}

/* ---- loud and quiet ---- */

static void test_clipped(void)
{
    for (int note = 28; note <= 76; note += 6) {
        make_sound(&guitar, hertz_of(note, 440), 44100, 30000, 0);
        for (int i = 0; i < PITCH_HISTORY; i++)
            samples[i] = fmax(fmin(samples[i] * 3.0, 32767), -32768);
        struct pitch pitch = heard(44100, QUIETEST);
        CHECK_NEAR(pitch_from_millihertz(pitch.millihertz, 440), note * 1000,
                   20);
    }
}

static void test_as_quiet_as_it_may_be(void)
{
    make_sound(&sine, 440, 44100, 100, 0);      /* 71 root mean square */
    struct pitch pitch = heard(44100, 60);
    CHECK_NEAR(pitch.level, 100 / sqrt(2), 1);
    CHECK_NEAR(pitch.millihertz, 440000, 440000 / 577.6);       /* 3 cents */
    CHECK_NUMBER(heard(44100, 80).millihertz, 0);
}

/* A microphone's zero is not always 0 */
static void test_sound_beside_zero(void)
{
    make_sound(&guitar, 110, 44100, 3000, 0);
    for (int i = 0; i < PITCH_HISTORY; i++)
        samples[i] += 5000;
    CHECK_NEAR(heard(44100, QUIETEST).millihertz, 110000, 100);
}

/* ---- nothing to tune ---- */

static void test_silence(void)
{
    memset(samples, 0, sizeof(samples));
    CHECK_NUMBER(heard(44100, 1).millihertz, 0);
    CHECK_NUMBER(heard(44100, 0).millihertz, 0);
    CHECK_NUMBER(heard(44100, 0).level, 0);
    for (int i = 0; i < PITCH_HISTORY; i++)
        samples[i] = -700;
    CHECK_NUMBER(heard(44100, 1).millihertz, 0);
}

static void test_noise(void)
{
    for (int i = 0; i < 1000; i++) {
        make_sound(&sine, 440, 44100, 0, i % 2 ? 300 : 30000);
        CHECK_NUMBER(heard(44100, QUIETEST).millihertz, 0);
    }
}

static void test_too_low(void)
{
    make_sound(&sine, 15, 44100, 8000, 0);
    CHECK_NUMBER(heard(44100, QUIETEST).millihertz, 0);
}

int main(void)
{
    srand(1);
    test_every_note();
    test_notes_with_noise();
    test_clipped();
    test_as_quiet_as_it_may_be();
    test_sound_beside_zero();
    test_silence();
    test_noise();
    test_too_low();
    return check_result();
}
