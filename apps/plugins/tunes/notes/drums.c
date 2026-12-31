/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The drums, worked out rather than recorded: a tone that falls and noise,
 * each fading at its own speed. */
#include "midi.h"

#define FIRST_DRUM  35
#define LAST_DRUM   81
#define HALVES      5                   /* until it is over */
#define FULL_PERCENT 220                /* a percent of the loudest */

struct drum {
    short from, to;                     /* Hz: the tone's fall */
    short second;                       /* percent of it: another tone */
    uint8_t tone, noise;                /* loudness, percent */
    uint8_t brightness;                 /* the noise: 0 dull .. 2 thin */
    short tone_half, noise_half;        /* ms */
    uint8_t bursts;                     /* of noise, as in a clap */
};

enum { KICK, SOFT_KICK, STICK, SNARE, SNARE_2, CLAP, TOM, HAT_CLOSED,
       HAT_OPEN, CRASH, RIDE, BELL, TAMBOURINE, COWBELL, CONGA, CONGA_MUTED,
       TIMBALE, AGOGO, SHAKER, WHISTLE, GUIRO, BLOCK, CUICA, TRIANGLE, KINDS };

static const struct drum kinds[KINDS] = {
    [KICK]        = { 170, 48, 0, 100, 10, 0, 90, 8, 1 },
    [SOFT_KICK]   = { 120, 42, 0, 95, 4, 0, 110, 8, 1 },
    [STICK]       = { 1700, 1500, 170, 55, 25, 1, 12, 8, 1 },
    [SNARE]       = { 230, 175, 160, 45, 60, 1, 45, 70, 1 },
    [SNARE_2]     = { 280, 200, 155, 42, 62, 1, 35, 55, 1 },
    [CLAP]        = { 0, 0, 0, 0, 80, 1, 0, 50, 4 },
    [TOM]         = { 150, 95, 0, 90, 10, 0, 130, 15, 1 },
    [HAT_CLOSED]  = { 0, 0, 0, 0, 48, 2, 0, 22, 1 },
    [HAT_OPEN]    = { 0, 0, 0, 0, 46, 2, 0, 160, 1 },
    [CRASH]       = { 0, 0, 0, 0, 55, 2, 0, 330, 1 },
    [RIDE]        = { 3900, 3900, 142, 9, 26, 2, 300, 240, 1 },
    [BELL]        = { 2600, 2600, 149, 26, 14, 2, 260, 200, 1 },
    [TAMBOURINE]  = { 6100, 6100, 131, 12, 38, 2, 70, 70, 2 },
    [COWBELL]     = { 562, 562, 150, 60, 4, 1, 70, 8, 1 },
    [CONGA]       = { 330, 300, 150, 75, 8, 1, 75, 8, 1 },
    [CONGA_MUTED] = { 360, 330, 150, 70, 14, 1, 22, 8, 1 },
    [TIMBALE]     = { 420, 390, 164, 65, 16, 1, 90, 20, 1 },
    [AGOGO]       = { 900, 900, 148, 55, 2, 1, 110, 8, 1 },
    [SHAKER]      = { 0, 0, 0, 0, 34, 2, 0, 30, 1 },
    [WHISTLE]     = { 2300, 2350, 0, 40, 5, 2, 200, 100, 1 },
    [GUIRO]       = { 0, 0, 0, 0, 40, 2, 0, 60, 6 },
    [BLOCK]       = { 1000, 980, 172, 70, 6, 1, 26, 6, 1 },
    [CUICA]       = { 420, 700, 200, 55, 4, 1, 90, 10, 1 },
    [TRIANGLE]    = { 5200, 5200, 137, 30, 4, 2, 300, 30, 1 },
};

/* General MIDI's keys, and percent of the kind's pitch */
static const struct { uint8_t kind, pitch; } drums[] = {
    { SOFT_KICK, 100 }, { KICK, 100 }, { STICK, 100 }, { SNARE, 100 },
    { CLAP, 100 }, { SNARE_2, 100 }, { TOM, 75 }, { HAT_CLOSED, 100 },
    { TOM, 90 }, { HAT_CLOSED, 85 }, { TOM, 108 }, { HAT_OPEN, 100 },
    { TOM, 128 }, { TOM, 152 }, { CRASH, 100 }, { TOM, 180 }, { RIDE, 100 },
    { CRASH, 80 }, { BELL, 100 }, { TAMBOURINE, 100 }, { CRASH, 125 },
    { COWBELL, 100 }, { CRASH, 90 }, { GUIRO, 70 }, { RIDE, 92 },
    { CONGA, 145 }, { CONGA, 105 }, { CONGA_MUTED, 100 }, { CONGA, 92 },
    { CONGA, 68 }, { TIMBALE, 100 }, { TIMBALE, 72 }, { AGOGO, 100 },
    { AGOGO, 70 }, { SHAKER, 80 }, { SHAKER, 110 }, { WHISTLE, 100 },
    { WHISTLE, 96 }, { GUIRO, 100 }, { GUIRO, 85 }, { BLOCK, 235 },
    { BLOCK, 100 }, { BLOCK, 74 }, { CUICA, 130 }, { CUICA, 90 },
    { TRIANGLE, 104 }, { TRIANGLE, 100 },
};

/* What fades from block to block as a drum is made */
struct making {
    const struct drum *drum;
    uint32_t phase, second_phase;
    int tone, noise;                    /* loudness now, 32767 is full */
    int low, before;                    /* the noise's filter */
};

static uint32_t phase_step(int hertz)
{
    return ((uint64_t)hertz << 32) / WAVE_RATE;
}

static int shaped_noise(struct making *making)
{
    int noise = wave_noise(), high = noise - making->before;

    making->before = noise;
    making->low += (noise - making->low) / 4;
    switch (making->drum->brightness) {
    case 0:
        return making->low * 2;
    case 1:
        return noise;
    default:
        return high * 3 / 4;
    }
}

static void add_tone(struct making *making, int32_t *block, int number)
{
    const struct drum *drum = making->drum;
    /* it falls fast at first: half of what is left in 16 ms */
    int above = (drum->from - drum->to) * 65536 >>
                MIN(number * WAVE_BLOCK / (WAVE_RATE / 60), 16);
    int hertz = drum->to + (above >> 16);
    uint32_t step = phase_step(hertz);
    uint32_t second_step = (uint64_t)step * drum->second / 100;

    for (int i = 0; i < WAVE_BLOCK; i++) {
        int sum = wave_sine(making->phase);

        if (drum->second)
            sum = (sum * 5 + wave_sine(making->second_phase) * 3) / 8;
        block[i] += sum * making->tone >> 15;
        making->phase += step;
        making->second_phase += second_step;
    }
}

static void add_noise(struct making *making, int32_t *block)
{
    for (int i = 0; i < WAVE_BLOCK; i++)
        block[i] += shaped_noise(making) * making->noise >> 15;
}

/* A clap is noise that begins again a few times, 10 ms apart */
static bool begins_again(const struct drum *drum, int number)
{
    const int blocks_apart = WAVE_RATE / 100 / WAVE_BLOCK;

    return number % blocks_apart == 0 && number / blocks_apart < drum->bursts;
}

/* What a drum may take, from the most memory to the least */
static const struct saving {
    short longest;                      /* ms */
    bool is_dull;                       /* half the frames a second */
} savings[MOST_THRIFT + 1] = {
    { 1200, false }, { 700, false }, { 350, false }, { 200, false },
    { 150, true }, { 100, true }, { 50, true },
};

static int drum_length(const struct drum *drum, int thrift)
{
    int half = MAX(drum->tone ? drum->tone_half : 0, drum->noise_half);
    int length = MIN(half * HALVES + drum->bursts * 10, savings[thrift].longest);

    return length * WAVE_RATE / 1000 / WAVE_BLOCK * WAVE_BLOCK;
}

/* What is left at the end fades over the last quarter */
static void fade_end(struct GWaveform *wave, int length)
{
    int fading = length / 4;

    for (int i = 0; i < fading; i++)
        wave->data[length - 1 - i] = wave->data[length - 1 - i] * i / fading;
}

/* Every two frames become one, and the rest of the memory is given back */
static void make_dull(struct GWaveform *wave)
{
    int size = wave->numSamples / 2;

    for (int i = 0; i < size && !sounds_are_only_measured; i++)
        wave->data[i] = (wave->data[2 * i] + wave->data[2 * i + 1]) / 2;
    wave->numSamples = size;
    wave->sampRate /= 2;
    memory_back_to(wave->data);
    memory_take(size * sizeof(wave->data[0]));
}

static void fill_wave(struct GWaveform *wave, const struct drum *drum,
                      int length)
{
    static int32_t block[WAVE_BLOCK];
    struct making making = { .drum = drum, .tone = drum->tone * FULL_PERCENT };
    int tone_fade = wave_fade(drum->tone_half);
    int noise_fade = wave_fade(drum->noise_half);

    for (int number = 0; number * WAVE_BLOCK < length; number++) {
        memset(block, 0, sizeof(block));
        if (begins_again(drum, number))
            making.noise = drum->noise * FULL_PERCENT;
        if (drum->tone)
            add_tone(&making, block, number);
        add_noise(&making, block);
        making.tone = (int64_t)making.tone * tone_fade >> 16;
        making.noise = (int64_t)making.noise * noise_fade >> 16;
        wave_store(wave, number * WAVE_BLOCK, block, WAVE_BLOCK);
    }
    fade_end(wave, length);
}

/* A kind's wave at its own pitch */
static struct GWaveform *make_kind(const struct drum *drum, int thrift)
{
    int length = drum_length(drum, thrift);
    struct GWaveform *wave = wave_new(length, 1);

    if (!wave)
        return NULL;
    if (!sounds_are_only_measured)
        fill_wave(wave, drum, length);
    if (savings[thrift].is_dull)
        make_dull(wave);
    return wave;
}

/* The drum of a key: its kind's wave, played faster or slower */
static struct GPatch *make_drum(int key, const struct GWaveform *kind)
{
    struct GPatch *patch = patch_new(1);
    struct GWaveform *wave = memory_take(sizeof(*wave));

    if (!patch || !wave)
        return NULL;
    *wave = *kind;
    wave->rootFreq = freqtable[key];
    wave->sampRate = kind->sampRate * drums[key - FIRST_DRUM].pitch / 100;
    patch->waveforms[0] = wave;
    return patch;
}

bool drums_make(int thrift)
{
    struct GWaveform *made[KINDS];

    memset(made, 0, sizeof(made));
    waves_start();
    for (int key = FIRST_DRUM; key <= LAST_DRUM; key++) {
        int kind = drums[key - FIRST_DRUM].kind;

        if (!midi_song.drum_keys[key] || drumSet[key])
            continue;
        if (!made[kind])
            made[kind] = make_kind(&kinds[kind], thrift);
        if (made[kind])
            drumSet[key] = make_drum(key, made[kind]);
        if (!drumSet[key])
            return false;
    }
    return true;
}
