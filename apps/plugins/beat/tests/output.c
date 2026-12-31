/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "output.h"

struct click clicks[MAX_CLICKS];
int click_count;

static unsigned rate;
static long frame;
static long tick;
static const struct mixer_play_cbs *playing;    /* NULL: stopped */

/* ---- in click.c's place ---- */

void click_prepare(enum click_sound sound, unsigned new_rate)
{
    (void)sound, (void)new_rate;
}

void click_start(enum click_kind kind, int gain)
{
    /* nothing is heard of a click that another takes the place of at once */
    if (click_count > 0 && clicks[click_count - 1].frame == frame)
        click_count--;
    if (gain > 0 && click_count < MAX_CLICKS)
        clicks[click_count++] = (struct click){ frame, kind, gain };
}

void click_render(int16_t *frames, int count)
{
    (void)frames;
    frame += count;
}

/* ---- the player ---- */

static void nothing(void)
{
}

static unsigned get_rate(void)
{
    return rate;
}

static void set_amplitude(int channel, unsigned amplitude)
{
    (void)channel, (void)amplitude;
}

static void play_data(int channel, const struct mixer_play_cbs *callbacks,
                      const void *start, size_t size)
{
    (void)channel, (void)start, (void)size;
    playing = callbacks;
}

static void stop(int channel)
{
    (void)channel;
    playing = NULL;
}

static int status(int channel)
{
    (void)channel;
    return playing ? CHANNEL_PLAYING : CHANNEL_STOPPED;
}

static size_t bytes_waiting(int channel)
{
    (void)channel;
    return 0;
}

static const struct test_api api = {
    &tick, nothing, nothing, get_rate, set_amplitude, play_data, stop, status,
    bytes_waiting,
};
const struct test_api *rb = &api;

/* ---- for the tests ---- */

void output_reset(unsigned new_rate)
{
    engine_stop();
    rate = new_rate;
    frame = tick = 0;
    click_count = 0;
    engine_set_sound(SOUND_WOOD, 100);
}

long output_frame(void)
{
    return frame;
}

void output_play(double seconds)
{
    double played = 0;

    while (playing && played < seconds * rate) {
        const void *start;
        size_t size = 0;
        playing->get_more(&start, &size);
        if (size == 0)
            playing = NULL;
        played += size / 4;
        tick = (int64_t)frame * HZ / rate;
    }
}

void output_take_channel(double seconds)
{
    playing = NULL;
    frame += seconds * rate;
    tick = (int64_t)frame * HZ / rate;
}

void output_change_rate(unsigned new_rate)
{
    rate = new_rate;
    playing->sampr_changed(new_rate);
}

void beat_by_hand(int beats, int unit, enum division division,
                  const char *pattern, int tempo)
{
    static struct part part;

    part = (struct part){
        .label = "", .beats = beats, .unit = unit, .tempo_unit = unit,
        .division = division, .gain = FULL_GAIN, .pattern = pattern,
    };
    engine_sequence = (struct sequence){
        .parts = &part, .part_count = 1, .tempo = tempo,
    };
}
