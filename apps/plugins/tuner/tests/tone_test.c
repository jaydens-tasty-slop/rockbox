/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The tone to tune by has the frequency that was asked for: its periods are
 * counted over a minute. */
#include "../../testing/check.h"
#include "../notes.h"
#include "../tone.h"
#include <stdlib.h>
#include "plugin.h"

static unsigned rate;
static const struct mixer_play_cbs *playing;

static void stop(int channel)
{
    (void)channel;
    playing = NULL;
}

static unsigned get_rate(void)
{
    return rate;
}

static void fade(bool do_fade, bool in)
{
    (void)do_fade, (void)in;
}

static void play(int channel, const struct mixer_play_cbs *callbacks,
                 const void *start, size_t size)
{
    (void)channel, (void)start, (void)size;
    playing = callbacks;
}

static const struct test_api api = { stop, get_rate, fade, play };
const struct test_api *rb = &api;

struct heard { int periods, loudest, frames_not_the_same; };

/* The sound rises through zero once in a period */
static struct heard listen(int seconds)
{
    struct heard heard = { 0, 0, 0 };
    const int16_t *frames;
    int before = 0;
    size_t size;

    for (long frame = 0; frame < (long)seconds * rate; ) {
        playing->get_more((const void **)&frames, &size);
        for (size_t i = 0; i < size / 4; i++, frame++) {
            int now = frames[2 * i];
            heard.frames_not_the_same += now != frames[2 * i + 1];
            heard.periods += before < 0 && now >= 0;
            heard.loudest = fmax(heard.loudest, abs(now));
            before = now;
        }
    }
    return heard;
}

int main(void)
{
    static const unsigned rates[] = { 44100, 48000 };
    static const struct { int note, periods_in_a_minute; } notes[] = {
        { 24, 1962 }, { 40, 4944 }, { 69, 26400 }, { 96, 125580 },
    };

    for (int i = 0; i < 8; i++) {
        rate = rates[i / 4];
        tone_start(millihertz_of_note(notes[i % 4].note, 440));
        struct heard heard = listen(60);
        CHECK_NEAR(heard.periods, notes[i % 4].periods_in_a_minute, 2);
        CHECK_NUMBER(heard.frames_not_the_same, 0);     /* left and right */
        CHECK(heard.loudest > 10000 && heard.loudest < 32767);
        tone_stop();
        CHECK(!playing);
    }
    return check_result();
}
