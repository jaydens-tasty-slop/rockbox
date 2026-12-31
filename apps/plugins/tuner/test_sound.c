/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "fixedpoint.h"
#include "test_sound.h"

#define FILE_NAME   PLUGIN_DATA_DIR "/tuner_test.txt"
#define MAX_TONES   32
#define PARTIALS    5
#define NOISE       60                  /* of 32767 */

/* An A string from 30 cents too low, turned up to 110 Hz */
static struct { int millihertz, milliseconds; } tones[MAX_TONES] = {
    { 0, 1000 }, { 108110, 1500 }, { 108900, 1200 }, { 109600, 1200 },
    { 110030, 4000 }, { 0, 2000 },
};
static int tone_count = 6;

static void read_tones(void)
{
    char line[40];
    int file = rb->open(FILE_NAME, O_RDONLY);

    if (file < 0)
        return;
    tone_count = 0;
    while (tone_count < MAX_TONES &&
           rb->read_line(file, line, sizeof(line)) > 0) {
        char *duration = rb->strchr(line, ' ');
        if (!duration)
            continue;
        tones[tone_count].millihertz = rb->atoi(line);
        tones[tone_count++].milliseconds = rb->atoi(duration + 1);
    }
    rb->close(file);
}

/* A weak fundamental and some overtones, as a small microphone hears a
 * string */
static int tone_sample(uint32_t phase)
{
    static const int16_t strengths[PARTIALS] = { 700, 3000, 2200, 1200, 700 };
    int64_t sum = 0;
    long cosine;

    for (int i = 0; i < PARTIALS; i++)
        sum += (int64_t)strengths[i] *
               fp_sincos((uint32_t)(phase * (i + 1)), &cosine);
    return sum >> 31;
}

void test_sound_read(int16_t *samples, int count, unsigned rate)
{
    static bool ready;
    static int tone, frames_left;
    static uint32_t phase;

    if (!ready) {
        read_tones();
        frames_left = tones[0].milliseconds * (rate / 1000);
        ready = true;
    }
    for (int i = 0; i < count; i++) {
        if (frames_left-- <= 0) {
            tone = (tone + 1) % tone_count;
            frames_left = tones[tone].milliseconds * (rate / 1000);
        }
        phase += ((uint64_t)tones[tone].millihertz << 32) / 1000 / rate;
        samples[i] = rb->rand() % NOISE - NOISE / 2 +
                     (tones[tone].millihertz ? tone_sample(phase) : 0);
    }
}
