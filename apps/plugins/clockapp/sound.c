/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sound.h"
#include "lib/ui/ui.h"

#define BEEP_HZ        1000
#define BEEP_AMPLITUDE 1000
#define BEEP_GAP       250      /* ms between two beeps */

/* Up to three beeps and a rest */
struct pattern {
    uint16_t beeps[3];          /* ms each; 0: none */
    uint16_t rest;              /* ms after the last */
    bool repeats;
    uint8_t longest;            /* it stops after these seconds; 0: never */
};

static const struct pattern patterns[SOUND_COUNT] = {
    [SOUND_ALARM] = { { 200, 200, 400 }, 1000, true, 0 },
    [SOUND_TIMER] = { { 200, 200, 400 }, 1500, true, 60 },
    [SOUND_GAME]  = { { 400, 0, 0 }, 0, false, 0 },
};

static bool wanted[SOUND_COUNT];
static long wanted_since[SOUND_COUNT];

#define NO_SOUND SOUND_COUNT
static enum sound playing = NO_SOUND;
static int next_beep;
static long next_beep_tick;

static enum sound first_wanted(void)
{
    for (int sound = 0; sound < SOUND_COUNT; sound++)
        if (wanted[sound])
            return sound;
    return NO_SOUND;
}

bool sound_is_on(enum sound sound)
{
    return wanted[sound];
}

bool sound_is_any_on(void)
{
    return first_wanted() != NO_SOUND;
}

void sound_start(enum sound sound)
{
    if (wanted[sound])
        return;
    wanted[sound] = true;
    wanted_since[sound] = *rb->current_tick;
    ui_log("beep start %d", sound);
    sound_poll();
}

void sound_stop(enum sound sound)
{
    if (!wanted[sound])
        return;
    wanted[sound] = false;
    ui_log("beep stop %d", sound);
}

static void play_next_beep(void)
{
    const struct pattern *pattern = &patterns[playing];
    int length = pattern->beeps[next_beep];
    bool is_last = next_beep == 2 || pattern->beeps[next_beep + 1] == 0;
    int pause = is_last ? pattern->rest : BEEP_GAP;

    rb->beep_play(BEEP_HZ, length, BEEP_AMPLITUDE);
    next_beep_tick = *rb->current_tick + (length + pause) * HZ / 1000;
    next_beep = is_last ? 0 : next_beep + 1;
    if (is_last && !pattern->repeats)
        sound_stop(playing);
}

static void stop_overdue(void)
{
    for (int sound = 0; sound < SOUND_COUNT; sound++) {
        int longest = patterns[sound].longest * HZ;
        if (longest && *rb->current_tick - wanted_since[sound] >= longest)
            sound_stop(sound);
    }
}

void sound_poll(void)
{
    stop_overdue();
    if (playing != first_wanted()) {
        playing = first_wanted();
        next_beep = 0;
        next_beep_tick = *rb->current_tick;
    }
    if (playing != NO_SOUND && !TIME_BEFORE(*rb->current_tick, next_beep_tick))
        play_next_beep();
}
