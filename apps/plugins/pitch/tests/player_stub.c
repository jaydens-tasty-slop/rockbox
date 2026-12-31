/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdarg.h>
#include <stdio.h>
#include "player_stub.h"

struct player_stub player;
static struct user_settings settings;
static long tick;

void player_reset(bool can_stretch)
{
    player = (struct player_stub){
        .pitch = 10000, .stretch = 10000, .can_stretch = can_stretch,
    };
    settings = (struct user_settings){ .timestretch_enabled = can_stretch };
}

void player_wait(int milliseconds)
{
    tick += milliseconds * HZ / 1000;
}

static void set_low_latency(bool low) { (void)low; }
static bool can_stretch(void) { return player.can_stretch; }
static int32_t get_stretch(void) { return player.stretch; }
static void set_stretch(int32_t percent) { player.stretch = percent; }
static int32_t get_pitch(void) { return player.pitch; }
static void set_pitch(int32_t pitch) { player.pitch = pitch; }
static int save_settings(void) { return 0; }
static int status(void) { return player.status; }
static struct mp3entry *current_track(void) { return &player.track; }
static void pause(void) { player.status |= AUDIO_STATUS_PAUSE; }
static void resume(void) { player.status &= ~AUDIO_STATUS_PAUSE; }

static void enable_stretch(bool enable)
{
    player.can_stretch = enable && !player.has_no_memory;
}

static unsigned sleep_ticks(unsigned ticks)
{
    tick += ticks;
    return 0;
}

static void say(int ticks, const char *format, ...)
{
    va_list values;

    (void)ticks;
    va_start(values, format);
    vsnprintf(player.said, sizeof(player.said), format, values);
    va_end(values);
}

static void seek(long position)
{
    player.track.elapsed = position;
    player.seeks++;
}

static char *find_last(const char *text, int c) { return strrchr(text, c); }
static char *find_first(const char *text, int c) { return strchr(text, c); }

static size_t copy_text(char *to, const char *from, size_t size)
{
    return snprintf(to, size, "%s", from);
}

/* another number for another path is all that is needed */
static uint32_t number_of(const void *data, uint32_t size, uint32_t start)
{
    for (uint32_t i = 0; i < size; i++)
        start = start * 31 + ((const uint8_t *)data)[i];
    return start;
}

static const struct test_api api = {
    &tick, &settings, set_low_latency, can_stretch, enable_stretch,
    get_stretch, set_stretch, get_pitch, set_pitch, save_settings, sleep_ticks,
    say, current_track, status, seek, pause, resume, find_last, find_first,
    strlen, copy_text, strcasecmp, number_of,
};
const struct test_api *rb = &api;
