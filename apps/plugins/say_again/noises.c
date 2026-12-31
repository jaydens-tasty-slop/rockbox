/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "noises.h"
#include "fixedpoint.h"
#include "lib/ui/ui_numbers.h"

/* How the voice is at a moment. It glides from each sound to the next. */
struct sound {
    unsigned short milliseconds;        /* until the next one */
    unsigned short hertz;               /* the buzz */
    unsigned short low, high;           /* the resonances: 300 and 2600 make
                                         * an ee, 800 and 1300 an ah */
    unsigned char voice, breath;        /* loudness of buzz and hiss, 0..100 */
};

/* A syllable that starts with an h and dies away */
#define HE(hertz, voice) \
    { 25, hertz, 420, 2500,     0, 45 }, \
    { 60, hertz, 420, 2500, voice, 12 }, \
    { 45, (hertz) * 9 / 10, 420, 2300, voice / 5, 5 }
#define HA(hertz, voice) \
    { 35, hertz, 850, 1500,     0, 60 }, \
    { 80, hertz, 850, 1500, voice, 15 }, \
    { 55, (hertz) * 8 / 10, 750, 1400, voice / 5, 8 }

static const struct sound hello[] = {
    { 60, 420, 320, 900, 0, 0 }, { 130, 520, 380, 900, 80, 0 },
    { 60, 640, 420, 1000, 60, 0 }, { 40, 600, 300, 800, 8, 0 },
    { 90, 760, 500, 1000, 85, 0 }, { 200, 720, 420, 900, 70, 0 },
    { 0, 560, 350, 800, 0, 0 },
};
static const struct sound giggle[] = {
    HE(640, 60), HE(700, 75), HE(680, 75), HE(640, 65), HE(590, 50),
    { 0, 520, 420, 2200, 0, 0 },
};
static const struct sound laugh[] = {
    HA(560, 70), HA(640, 85), HA(620, 90), HA(590, 90), HA(560, 80),
    HA(520, 70), HA(490, 50), { 0, 440, 700, 1300, 0, 0 },
};
static const struct sound hiccup[] = {
    { 15, 480, 500, 1700, 0, 0 }, { 45, 560, 500, 1900, 90, 0 },
    { 25, 1100, 450, 2300, 60, 0 }, { 0, 1200, 400, 2300, 0, 0 },
};
static const struct sound coo[] = {
    { 80, 380, 320, 800, 0, 10 }, { 200, 440, 360, 850, 60, 4 },
    { 260, 540, 380, 900, 65, 4 }, { 260, 460, 340, 800, 50, 4 },
    { 0, 380, 300, 750, 0, 0 },
};
/* An indrawn "ah, ah", and out with it */
static const struct sound sneeze[] = {
    { 40, 520, 800, 1500, 0, 90 }, { 90, 760, 900, 1900, 45, 60 },
    { 30, 780, 700, 2600, 20, 100 }, { 180, 520, 600, 3400, 0, 100 },
    { 90, 420, 400, 1200, 60, 30 }, { 0, 320, 350, 1000, 0, 0 },
};
static const struct sound yawn[] = {
    { 250, 330, 500, 1200, 0, 25 }, { 450, 430, 850, 1400, 45, 30 },
    { 550, 560, 900, 1400, 60, 25 }, { 400, 330, 600, 1100, 45, 30 },
    { 200, 240, 380, 900, 15, 25 }, { 0, 220, 320, 800, 0, 0 },
};
static const struct sound wake[] = {
    { 30, 500, 450, 1800, 0, 30 }, { 120, 820, 600, 1700, 85, 5 },
    { 60, 900, 500, 1500, 60, 0 }, { 0, 820, 400, 1300, 0, 0 },
};
static const struct sound hop[] = {
    { 25, 380, 400, 1000, 0, 10 }, { 160, 420, 450, 1100, 75, 0 },
    { 60, 860, 600, 1700, 60, 0 }, { 0, 900, 500, 1500, 0, 0 },
};
static const struct sound kick[] = {
    HE(780, 60), HE(860, 70), { 40, 820, 420, 2500, 0, 0 },
    HE(880, 60), HE(800, 40), { 0, 700, 400, 2300, 0, 0 },
};
static const struct sound stomp[] = {
    { 20, 180, 350, 800, 0, 60 }, { 60, 230, 420, 1000, 90, 30 },
    { 110, 190, 380, 900, 60, 10 }, { 0, 150, 300, 800, 0, 0 },
};
static const struct sound snore[] = {
    { 700, 130, 300, 1500, 0, 5 }, { 500, 130, 320, 1700, 12, 30 },
    { 350, 120, 300, 1500, 3, 8 }, { 900, 110, 260, 2400, 0, 22 },
    { 0, 110, 260, 2200, 0, 0 },
};

static const struct sound *const noises[NOISES] = {
    [NOISE_HELLO] = hello, [NOISE_GIGGLE] = giggle, [NOISE_LAUGH] = laugh,
    [NOISE_HICCUP] = hiccup, [NOISE_COO] = coo, [NOISE_SNEEZE] = sneeze,
    [NOISE_YAWN] = yawn, [NOISE_WAKE] = wake, [NOISE_HOP] = hop,
    [NOISE_KICK] = kick, [NOISE_STOMP] = stomp, [NOISE_SNORE] = snore,
};

/* ---- the voice ---- */

#define ONE         (1 << 30)   /* of the resonators' factors */
#define EXTRA_BITS  8           /* their samples have these more */
#define BAND_HERTZ  130         /* a resonance's width */
#define STEP        32          /* samples between changes of the sound */
#define LOUDNESS    9000

/* Lets one frequency through */
struct resonator {
    int32_t feedback, loss, gain;
    int32_t last, before_last;          /* that came out */
};

static struct {
    const struct sound *sound;          /* gliding from this to the next */
    int rate;
    int done;                           /* samples of it that are made */
    uint32_t phase, hiss;
    struct resonator low, high;
    int32_t last_input[2];
} mouth;

static inline int32_t scale(int32_t value, int32_t factor)
{
    return ((int64_t)value * factor) >> 30;
}

static void tune(struct resonator *resonator, int hertz)
{
    long cosine;
    int32_t keep = ONE - (int64_t)ONE * 314 * BAND_HERTZ / 100 / mouth.rate;

    fp_sincos(((uint64_t)hertz << 32) / mouth.rate, &cosine);
    /* the cosine is in 2^31ths; as 2^30ths it is doubled, as it should be */
    resonator->feedback = scale(keep, cosine);
    resonator->loss = scale(keep, keep);
    resonator->gain = (ONE - resonator->loss) / 2;
}

static int32_t resonate(struct resonator *resonator, int32_t change)
{
    int32_t out = scale(change, resonator->gain) +
                  scale(resonator->last, resonator->feedback) -
                  scale(resonator->before_last, resonator->loss);

    resonator->before_last = resonator->last;
    resonator->last = out;
    return out;
}

static int hiss(void)
{
    mouth.hiss = mouth.hiss * 1103515245 + 12345;
    return (int)(mouth.hiss >> 17) - 16384;
}

static int glide(int from, int to, int done, int length)
{
    return from + (to - from) * done / length;
}

/* Up to STEP samples of the present sound */
static void make(int16_t *samples, int count, int length)
{
    const struct sound *from = mouth.sound, *to = from + 1;
    int voice = glide(from->voice, to->voice, mouth.done, length);
    int voice_after = glide(from->voice, to->voice, mouth.done + count, length);
    int breath = glide(from->breath, to->breath, mouth.done, length);
    uint32_t turn = ((uint64_t)glide(from->hertz, to->hertz, mouth.done,
                                     length) << 32) / mouth.rate;

    tune(&mouth.low, glide(from->low, to->low, mouth.done, length));
    tune(&mouth.high, glide(from->high, to->high, mouth.done, length));
    for (int i = 0; i < count; i++) {
        int buzz = (int)(mouth.phase >> 17) - 16384;
        int loud = voice * 32 + (voice_after - voice) * 32 * i / count;
        int32_t input = (buzz * loud / 32 + hiss() * breath / 3) *
                        ((1 << EXTRA_BITS) / 64);
        int32_t change = input - mouth.last_input[1];

        mouth.phase += turn;
        mouth.last_input[1] = mouth.last_input[0];
        mouth.last_input[0] = input;
        int32_t sung = resonate(&mouth.low, change) +
                       resonate(&mouth.high, change);
        samples[i] = ui_clamp(sung / (1 << EXTRA_BITS) * LOUDNESS / 8192,
                              -30000, 30000);
    }
    mouth.done += count;
}

void noise_start(enum noise noise, int rate)
{
    memset(&mouth, 0, sizeof(mouth));
    mouth.sound = noises[noise];
    mouth.rate = rate;
    mouth.hiss = 1;
}

int noise_read(int16_t *samples, int count)
{
    int made = 0;

    while (made < count && mouth.sound->milliseconds) {
        int length = mouth.sound->milliseconds * mouth.rate / 1000;
        int now = MIN(MIN(STEP, count - made), length - mouth.done);

        make(samples + made, now, length);
        made += now;
        if (mouth.done == length) {
            mouth.sound++;
            mouth.done = 0;
        }
    }
    return made;
}
