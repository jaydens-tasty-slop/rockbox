/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A click is one or two sine tones that die away. Each is a resonator: from
 * two samples follows the next, 2r cos(w) y1 - r^2 y2, where w is the tone's
 * angle per sample and r (just under 1) how much is left after one. */
#include "click.h"
#include "plugin.h"
#include "fixedpoint.h"
#include "lib/ui/ui_numbers.h"

#define TONES       2
#define ONE         (1 << 30)   /* of the factors */
#define LEVEL_BITS  13          /* the samples carry this many bits more */

struct tone_design {
    uint16_t hertz;             /* 0: no tone */
    uint8_t decay;              /* ms to fall to about a third */
    uint8_t percent;            /* loudness */
};

/* `square`: only the tone's sign is used, at the loudness of its decay. It is
 * harsh and carries through a loud band, as the old metronome's did. */
static const struct {
    bool square;
    struct tone_design tones[CLICK_KINDS][TONES];
} designs[SOUND_COUNT] = {
    [SOUND_WOOD] = { false, {
        [CLICK_ACCENT]   = { { 1850, 14, 65 }, { 2960,  7, 30 } },
        [CLICK_NORMAL]   = { { 1230, 14, 50 }, { 1990,  7, 22 } },
        [CLICK_DIVISION] = { {  920,  9, 24 }, { 1500,  5, 10 } } } },
    [SOUND_BELL] = { false, {
        [CLICK_ACCENT]   = { { 1760, 90, 55 }, { 4750, 35, 30 } },
        [CLICK_NORMAL]   = { { 1175, 60, 45 }, { 3170, 25, 20 } },
        [CLICK_DIVISION] = { {  880, 25, 22 }, { 2370, 12, 10 } } } },
    [SOUND_BEEP] = { false, {
        [CLICK_ACCENT]   = { { 1568, 30, 80 }, { 0, 0, 0 } },
        [CLICK_NORMAL]   = { { 1047, 30, 60 }, { 0, 0, 0 } },
        [CLICK_DIVISION] = { {  784, 15, 28 }, { 0, 0, 0 } } } },
    [SOUND_LOUD] = { true, {
        [CLICK_ACCENT]   = { { 1840, 12, 95 }, { 0, 0, 0 } },
        [CLICK_NORMAL]   = { { 1190, 12, 85 }, { 0, 0, 0 } },
        [CLICK_DIVISION] = { {  880,  8, 40 }, { 0, 0, 0 } } } },
};

/* A tone worked out for the sample rate */
struct tone {
    int32_t feedback;           /* 2r cos(w), in 1/ONE */
    int32_t loss;               /* r^2 */
    int32_t decay;              /* r */
    int32_t before_start;       /* the sample before the first, which is 0 */
    int32_t level;
};
static struct tone prepared[CLICK_KINDS][TONES];

/* The click that is sounding */
static struct {
    struct tone tone;
    int32_t last, before_last;
} voices[TONES];
static int gain;
static bool square;

static inline int32_t scale(int32_t value, int32_t factor)
{
    return ((int64_t)value * factor) >> 30;
}

static struct tone prepare_tone(const struct tone_design *design,
                                unsigned rate)
{
    struct tone tone = { 0 };
    long cosine;

    if (design->hertz == 0 || design->hertz >= rate / 2)
        return tone;
    /* the angle as a part of 2^32; the sine and cosine as parts of 2^31 */
    unsigned long phase = ((uint64_t)design->hertz << 32) / rate;
    long sine = fp_sincos(phase, &cosine);

    tone.decay = ONE - (int64_t)ONE * 1000 / (design->decay * rate);
    tone.loss = scale(tone.decay, tone.decay);
    /* 2^31ths taken as 2^30ths: that is the 2 in 2r cos(w) */
    tone.feedback = scale(tone.decay, cosine);
    tone.level = (INT16_MAX * design->percent / 100) << LEVEL_BITS;
    tone.before_start = -(((int64_t)tone.level * sine) >> 31);
    return tone;
}

void click_prepare(enum click_sound sound, unsigned rate)
{
    square = designs[sound].square;
    for (int kind = 0; kind < CLICK_KINDS; kind++)
        for (int i = 0; i < TONES; i++)
            prepared[kind][i] = prepare_tone(&designs[sound].tones[kind][i],
                                             rate);
}

void click_start(enum click_kind kind, int new_gain)
{
    gain = new_gain;
    for (int i = 0; i < TONES; i++) {
        voices[i].tone = prepared[kind][i];
        voices[i].last = 0;
        voices[i].before_last = prepared[kind][i].before_start;
    }
}

/* The next sample of a tone, with LEVEL_BITS more */
static int32_t next_sample(int index)
{
    struct tone *tone = &voices[index].tone;
    int32_t sample = scale(voices[index].last, tone->feedback) -
                     scale(voices[index].before_last, tone->loss);

    voices[index].before_last = voices[index].last;
    voices[index].last = sample;
    if (!square)
        return sample;
    tone->level = scale(tone->level, tone->decay);
    return sample < 0 ? -tone->level : tone->level;
}

void click_render(int16_t *frames, int count)
{
    for (int i = 0; i < count; i++) {
        int32_t sample = (next_sample(0) + next_sample(1)) /
                         (1 << LEVEL_BITS);
        int16_t output = ui_clamp(sample * gain / 256, INT16_MIN, INT16_MAX);
        *frames++ = output;
        *frames++ = output;
    }
}
