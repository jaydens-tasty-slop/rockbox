/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "test_signal.h"
#include "../multiplayer/mp_lobby.h"
#include "conversation.h"

#define SOUND_HZ        44100
#define TONE_SAMPLES    (SOUND_HZ * 3 / 10)
#define EVERY_SAMPLES   (SOUND_HZ * 199 / 100)  /* not in step with ticks */
#define LOUD            500     /* the tone has 8000, a quarter of it while
                                 * both talk */
#define QUIET_SAMPLES   (SOUND_HZ / 2)          /* before a tone's start */
#define REPORT_TICKS    (10 * HZ)
#define TALK_TICKS      (60 * HZ)
#define LOAD_TICKS      (10 * HZ)

/* 1002 Hz */
static const int16_t tone[44] = {
    0, 1139, 2254, 3323, 4325, 5239, 6046, 6730, 7277, 7676, 7919,
    8000, 7919, 7676, 7277, 6730, 6046, 5239, 4325, 3323, 2254, 1139,
    0, -1139, -2254, -3323, -4325, -5239, -6046, -6730, -7277, -7676, -7919,
    -8000, -7919, -7676, -7277, -6730, -6046, -5239, -4325, -3323, -2254, -1139,
};

static volatile bool running, calls;
static volatile int tone_left, until_next, quiet;
static volatile long sent_at;
static volatile bool waiting;
/* Round trips, ticks; only the interrupt writes them */
static volatile int sent, came, sum, shortest, longest;

static unsigned idle_count;             /* a tick */
static long began, report_due;
static bool done;

int16_t test_sample(void)
{
    if (!running)
        return 0;
    if (calls && --until_next <= 0)
    {
        until_next = EVERY_SAMPLES;
        tone_left = TONE_SAMPLES;
        sent_at = *rb->current_tick;
        waiting = true;
        sent++;
    }
    if (tone_left <= 0)
        return 0;
    tone_left--;
    return tone[tone_left % 44];
}

static void tone_begins(void)
{
    int trip = *rb->current_tick - sent_at;

    if (!calls)
    {
        tone_left = TONE_SAMPLES;
        came++;
        return;
    }
    if (!waiting)
        return;
    waiting = false;
    came++;
    sum += trip;
    shortest = MIN(shortest, trip);
    longest = MAX(longest, trip);
}

void test_heard(int sample)
{
    if (!running)
        return;
    if (abs(sample) < LOUD)
    {
        if (quiet < QUIET_SAMPLES)
            quiet++;
        return;
    }
    if (quiet == QUIET_SAMPLES)
        tone_begins();
    quiet = 0;
}

/* ---- The load: how often the spare time lets a loop come around, which
 * lets the other threads run each time ---- */

static unsigned count_until_tick(void)
{
    long tick = *rb->current_tick;
    unsigned count = 0;

    while (*rb->current_tick == tick)
    {
        rb->yield();
        count++;
    }
    return count;
}

void test_measure_idle(void)
{
    const int ticks = 3 * HZ;
    uint64_t count = 0;

    rb->splash(0, "Measuring the idle CPU");
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);                /* as during the talk */
#endif
    for (int i = 0; i < ticks; i++)
        count += count_until_tick();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    idle_count = count / ticks;
}

/* In the place of the waiting between two of the talk's ticks */
static void measure_load(void)
{
    uint64_t count = 0;
    long begin = *rb->current_tick;
    int load;

    while (*rb->current_tick - begin < LOAD_TICKS)
    {
        count += count_until_tick();
        if ((*rb->current_tick - begin) % 2 == 0)
        {
            conversation_tick(true);
            mp_poll_now();
        }
    }
    load = 1000 - (int)(count * 1000 / LOAD_TICKS / MAX(idle_count, 1));
    ui_log("talk test: load %d.%d%% at %ld MHz", load / 10, abs(load) % 10,
           (long)
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
           *rb->cpu_frequency / 1000000
#else
           0
#endif
           );
}

/* ---- */

static void report(const char *when)
{
    struct conversation_counts counts;
    int trips = MAX(came, 1), half = 1000 / HZ / 2;

    conversation_counts(&counts);
    if (calls && came > 0)
        ui_log("talk test: %s: one way %d ms (%d to %d), %d of %d tones",
               when, sum * half / trips, shortest * half, longest * half,
               came, sent);
    else
        ui_log("talk test: %s: %d tones came", when, came);
    ui_log("talk test: %s: sent %d, left out %d, waiting %d", when,
           counts.numbered, counts.left_out, counts.waiting);
    ui_log("talk test: %s: played %d, missing %d, skipped %d, late %d, buffer %d",
           when, counts.played, counts.missing, counts.skipped,
           counts.too_late, counts.target);
}

void test_begin(void)
{
    calls = mp_is_host();
    until_next = SOUND_HZ * 2;          /* the buffers settle first */
    tone_left = 0;
    quiet = QUIET_SAMPLES;
    waiting = false;
    sent = came = sum = longest = 0;
    shortest = 1000000;
    began = *rb->current_tick;
    report_due = began + REPORT_TICKS;
    done = false;
    running = true;
    ui_log("talk test: begins, %s", calls ? "calls" : "answers");
}

void test_tick(void)
{
    if (done || TIME_BEFORE(*rb->current_tick, report_due))
        return;
    report_due += REPORT_TICKS;
    if (TIME_BEFORE(*rb->current_tick, began + TALK_TICKS))
    {
        report("so far");
        return;
    }
    done = true;
    report("total");
    measure_load();
    ui_log("talk test: done");
}
