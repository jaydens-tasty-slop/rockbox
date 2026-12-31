/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "voice.h"

#define NOISE_UNIT      16
#define OVER_NOISE      9       /* dB */
#define LEAST           36      /* dB: below this it is never speech */
#define LOUD_PACKETS    2       /* a click is shorter */
#define HOLD_PACKETS    18      /* 0.57 s: between words */

int loudness(const int16_t *samples, int count)
{
    /* 10 log10(1 + i/8) */
    static const uint8_t eighths[8] = { 0, 1, 1, 1, 2, 2, 2, 3 };
    uint64_t sum = 0;
    uint32_t power;
    int bits = 0;

    for (int i = 0; i < count; i++)
        sum += (uint32_t)(samples[i] * samples[i]);
    if (count <= 0)
        return 0;
    /* in 32 bits: the 64-bit division is large on a player */
    power = (uint32_t)(sum >> 8) / count << 8;
    if (sum >> 32 == 0)
        power = (uint32_t)sum / count;
    if (power == 0)
        return 0;
    while (power >> bits > 1)
        bits++;
    return bits * 301 / 100
         + eighths[(bits >= 3 ? power >> (bits - 3) : power << (3 - bits)) & 7];
}

int loudness_percent(int decibels)
{
    const int silent = 34, full = 80;
    int percent = (decibels - silent) * 100 / (full - silent);

    return percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

/* Down at once in a pause, up slowly: speech lasts longer than its pauses */
static void learn_noise(struct voice *voice, int decibels)
{
    int level = decibels * NOISE_UNIT;

    if (voice->noise == 0 || level < voice->noise)
        voice->noise = level > 0 ? level : 1;
    else
        voice->noise++;         /* 2 dB a second */
}

bool voice_update(struct voice *voice, int decibels, bool learn)
{
    if (learn)
        learn_noise(voice, decibels);
    bool loud = decibels >= LEAST
             && decibels * NOISE_UNIT > voice->noise + OVER_NOISE * NOISE_UNIT;

    voice->loud_packets = loud ? voice->loud_packets + 1 : 0;
    if (voice->loud_packets >= LOUD_PACKETS)
        voice->hold = HOLD_PACKETS;
    else if (voice->hold > 0)
        voice->hold--;
    return voice->hold > 0;
}
