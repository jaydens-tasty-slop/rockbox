/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The codec and the resampler: how much of a sound is left, and that a packet
 * decodes without the ones before it */
#include "talkie_check.h"
#include "packet.h"
#include "resample.h"

enum { PACKETS = 60, LOW = PACKETS * SOUND_SAMPLES, HIGH = LOW * RESAMPLE_RATIO };

static int16_t high[HIGH], low[LOW], decoded[LOW], played[HIGH];
static uint8_t packets[PACKETS][SOUND_BYTES];

static void make_tone(int16_t *to, int count, double hz, double rate, double size)
{
    for (int i = 0; i < count; i++)
        to[i] = lrint(size * sin(2 * M_PI * hz * i / rate));
}

/* A voice of sorts: a gliding tone with its harmonics, in syllables */
static void make_voice(int16_t *to, int count, double rate)
{
    double phase = 0;

    for (int i = 0; i < count; i++)
    {
        double t = i / rate, sum = 0;
        phase += 2 * M_PI * (120 + 30 * sin(2 * M_PI * 0.7 * t)) / rate;
        for (int n = 1; n < 25; n++)
            sum += sin(n * phase) / n * (n % 5 == 0 ? 2 : 1);
        to[i] = lrint(5000 * sum * fabs(sin(2 * M_PI * 2 * t)));
    }
}

/* What is left when the best copy of `from`, `late` samples on, is taken out */
static double signal_to_noise(const int16_t *from, const int16_t *to, int count,
                              int late)
{
    double cross = 0, power = 0, noise = 0, signal = 0, gain;

    for (int i = late + 2000; i < count; i++)
    {
        cross += (double)to[i] * from[i - late];
        power += (double)from[i - late] * from[i - late];
    }
    gain = cross / power;
    for (int i = late + 2000; i < count; i++)
    {
        double wanted = gain * from[i - late];
        signal += wanted * wanted;
        noise += (to[i] - wanted) * (to[i] - wanted);
    }
    return decibels(signal / noise);
}

/* In pieces of RESAMPLE_MAX, as the plugin does it */
static void all_down(struct downsampler *state)
{
    for (int i = 0; i < LOW; i += RESAMPLE_MAX)
        downsample(state, high + i * RESAMPLE_RATIO, low + i, RESAMPLE_MAX);
}

static void all_up(struct upsampler *state)
{
    for (int i = 0; i < LOW; i += RESAMPLE_MAX)
        upsample(state, decoded + i, played + i * RESAMPLE_RATIO,
                 RESAMPLE_MAX);
}

static void pack_all(void)
{
    struct adpcm_state encoder = { 0, 0 };

    for (int i = 0; i < PACKETS; i++)
    {
        sound_pack(packets[i], &encoder, low + i * SOUND_SAMPLES, 50);
        sound_set_number(packets[i], 65500 + i);
    }
}

static void unpack_one(int index, int16_t *to)
{
    struct sound_packet packet;

    CHECK(sound_unpack(&packet, packets[index], SOUND_BYTES));
    CHECK(packet.number == (uint16_t)(65500 + index) && packet.level == 50);
    adpcm_decode(&packet.start, packet.codes, SOUND_SAMPLES, to);
}

static void test_codec(void)
{
    static int16_t alone[SOUND_SAMPLES];
    double ratio;

    make_voice(low, LOW, SOUND_RATE);
    pack_all();
    for (int i = 0; i < PACKETS; i++)
        unpack_one(i, decoded + i * SOUND_SAMPLES);
    ratio = signal_to_noise(low, decoded, LOW, 0);
    printf("  codec: voice-like sound %.1f dB over its noise\n", ratio);
    CHECK(ratio > 15);
    /* any one alone gives the same as in the row */
    unpack_one(41, alone);
    CHECK(memcmp(alone, decoded + 41 * SOUND_SAMPLES, sizeof(alone)) == 0);
}

static void test_bad_packets(void)
{
    struct sound_packet packet;
    uint8_t bytes[SOUND_BYTES];
    int16_t samples[SOUND_SAMPLES];

    memset(bytes, 0xFF, sizeof(bytes));
    CHECK(!sound_unpack(&packet, bytes, SOUND_BYTES));
    bytes[0] = MESSAGE_SOUND;
    CHECK(!sound_unpack(&packet, bytes, SOUND_BYTES - 1));
    CHECK(sound_unpack(&packet, bytes, SOUND_BYTES));
    CHECK(packet.level == 100);
    adpcm_decode(&packet.start, packet.codes, SOUND_SAMPLES, samples);
}

static double passed(double hz)
{
    struct downsampler state = { .level = 0 };
    double power = 0;

    make_tone(high, HIGH, hz, 44100, 10000);
    all_down(&state);
    for (int i = LOW / 2; i < LOW; i++)
        power += (double)low[i] * low[i];
    return decibels(power / (LOW / 2) / (10000.0 * 10000 / 2));
}

static void test_filter(void)
{
    static const double heard[] = { 200, 1000, 3000, 4000 };
    static const double folded[] = { 7000, 8000, 10000, 12000, 20000 };

    for (int i = 0; i < 4; i++)
        CHECK(fabs(passed(heard[i])) < 1);
    for (int i = 0; i < 5; i++)
        CHECK(passed(folded[i]) < -45);
}

static void test_offset(void)
{
    struct downsampler state = { .level = 0 };

    for (int i = 0; i < HIGH; i++)
        high[i] = 3000;
    all_down(&state);
    CHECK(abs(low[LOW - 1]) < 5);
}

/* 44.1 kHz down, coded, up again */
static void test_whole_way(void)
{
    struct downsampler down = { .level = 0 };
    struct upsampler up = { { 0 } };
    double ratio;

    make_tone(high, HIGH, 1000, 44100, 12000);
    all_down(&down);
    pack_all();
    for (int i = 0; i < PACKETS; i++)
        unpack_one(i, decoded + i * SOUND_SAMPLES);
    all_up(&up);
    /* Both filters: half their length each, less where a packet starts */
    ratio = -100;
    for (int late = 30; late < 60; late++)
        ratio = fmax(ratio, signal_to_noise(high, played, HIGH, late));
    printf("  down, coded and up: 1 kHz %.1f dB over its noise\n", ratio);
    CHECK(ratio > 20);
}

int main(void)
{
    test_codec();
    test_bad_packets();
    test_filter();
    test_offset();
    test_whole_way();
    printf("ok     talkie: codec, packets, resampler\n");
    return 0;
}
