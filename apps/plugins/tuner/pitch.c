/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "pitch.h"
#include "lib/ui/ui_numbers.h"

#define REDUCTION       4               /* the search uses one sample in 4 */
#define REDUCED         (PITCH_HISTORY / REDUCTION)
#define REDUCED_PEAK    1023            /* what it is scaled to, so that the
                                         * sums fit in 32 bits */
#define LONGEST_LAG     (PITCH_MAX_RATE / REDUCTION / PITCH_LOWEST_HZ + 2)
#define SHORTEST_LAG    2
#define SEARCH_WINDOW   (REDUCED - LONGEST_LAG)
#define FINE_WINDOW     2048

/* Unlikeness of the sound and itself moved by a lag, against the average of
 * the shorter lags: 0 is the same, ONE is as unlike as any */
#define ONE             1024
#define CLEAR           (ONE * 15 / 100)    /* this good is taken at once */
#define PASSABLE        (ONE * 35 / 100)    /* else the best, if below this */
/* A lag of two or three periods is taken instead if it is better by this:
 * then the first was only a strong overtone's */
#define MUCH_BETTER     (ONE * 6 / 100)

#define LAG_ONE         256             /* lags between samples: 1/256ths */
/* The points a valley's bottom is worked out from are this part of a period
 * apart: close enough for a sound with 8 strong partials */
#define PERIOD_PARTS    64
#define MOST_APART      (LONGEST_LAG * REDUCTION / PERIOD_PARTS + 1)

static int16_t history[PITCH_HISTORY];
static int16_t reduced[REDUCED];
static uint16_t unlikeness[LONGEST_LAG + 1];
static unsigned rate = 44100;

void pitch_reset(unsigned new_rate)
{
    rate = new_rate;
    memset(history, 0, sizeof(history));
}

void pitch_feed(const int16_t *samples, int count)
{
    memmove(history, history + count,
            (PITCH_HISTORY - count) * sizeof(history[0]));
    memcpy(history + PITCH_HISTORY - count, samples,
           count * sizeof(history[0]));
}

/* ---- preparing ---- */

static int history_mean(void)
{
    int32_t sum = 0;

    for (int i = 0; i < PITCH_HISTORY; i++)
        sum += history[i];
    return sum / PITCH_HISTORY;
}

static int history_level(int mean)
{
    uint64_t sum = 0;

    for (int i = 0; i < PITCH_HISTORY; i++) {
        int32_t sample = history[i] - mean;
        sum += (int64_t)sample * sample;
    }
    return ui_square_root(sum / PITCH_HISTORY);
}

/* A sample of the reduced sound is the weighted sum of 7 around it (1 2 3 4
 * 3 2 1), which keeps out most of what is too high for the reduced rate */
static int32_t smoothed(int index)
{
    static const uint8_t weights[] = { 1, 2, 3, 4, 3, 2, 1 };
    int32_t sum = 0;

    for (int i = 0; i < 7; i++) {
        int at = index + i - 3;
        if (at >= 0 && at < PITCH_HISTORY)
            sum += weights[i] * history[at];
    }
    return sum;
}

static void reduce(int mean)
{
    static int32_t sums[REDUCED];
    int32_t peak = 1;

    for (int i = 0; i < REDUCED; i++) {
        sums[i] = smoothed(i * REDUCTION + REDUCTION / 2) - 16 * mean;
        int32_t size = sums[i] < 0 ? -sums[i] : sums[i];
        if (size > peak)
            peak = size;
    }
    for (int i = 0; i < REDUCED; i++)
        reduced[i] = (int64_t)sums[i] * REDUCED_PEAK / peak;
}

/* ---- the search ---- */

static uint32_t difference_at(int lag)
{
    uint32_t sum = 0;

    for (int i = 0; i < SEARCH_WINDOW; i++) {
        int32_t difference = reduced[i] - reduced[i + lag];
        sum += difference * difference;
    }
    return sum;
}

static int longest_lag(void)
{
    int lag = rate / REDUCTION / PITCH_LOWEST_HZ + 1;

    return lag < LONGEST_LAG ? lag : LONGEST_LAG;
}

static void measure_unlikeness(void)
{
    uint64_t sum = 0;

    unlikeness[0] = ONE;
    for (int lag = 1; lag <= longest_lag(); lag++) {
        uint32_t difference = difference_at(lag);
        sum += difference;
        uint64_t relative = sum ? (uint64_t)difference * lag * ONE / sum
                                : ONE;
        unlikeness[lag] = relative < UINT16_MAX ? relative : UINT16_MAX;
    }
}

/* From a lag on down the slope to the bottom of its valley */
static int valley_bottom(int lag)
{
    while (lag < longest_lag() && unlikeness[lag + 1] < unlikeness[lag])
        lag++;
    return lag;
}

static int best_lag_between(int first, int last)
{
    int best = first;

    for (int lag = first; lag <= last; lag++)
        if (unlikeness[lag] < unlikeness[best])
            best = lag;
    return best;
}

static int first_clear_valley(void)
{
    for (int lag = SHORTEST_LAG; lag <= longest_lag(); lag++)
        if (unlikeness[lag] < CLEAR)
            return valley_bottom(lag);
    return 0;
}

/* About one period in reduced samples, or 0 */
static int find_period(void)
{
    int lag = first_clear_valley();

    if (lag)
        return lag;
    lag = best_lag_between(SHORTEST_LAG, longest_lag());
    /* the best is not a valley if it is at the end */
    if (lag == longest_lag() || unlikeness[lag] >= PASSABLE)
        return 0;
    return lag;
}

/* ---- sharpening ---- */

static uint64_t fine_difference_at(int lag)
{
    uint64_t sum = 0;

    for (int i = 0; i < FINE_WINDOW; i++) {
        int32_t difference = history[i] - history[i + lag];
        sum += (int64_t)difference * difference;
    }
    return sum;
}

struct valley {
    int lag;                    /* 1/LAG_ONE samples */
    int depth;                  /* how unlike it is there: 0..ONE and more */
};

/* The bottom of a parabola through three points around `lag`, `apart` lags
 * from each other. The valley of a low note is wide and flat, and noise moves
 * its lowest point: there points further apart tell better where it is. */
static struct valley fit_valley(int lag, int apart, uint64_t unlike)
{
    uint64_t before = fine_difference_at(lag - apart);
    uint64_t here = fine_difference_at(lag);
    uint64_t after = fine_difference_at(lag + apart);
    /* scaled down: the sums have up to 43 bits */
    int64_t bend = ((int64_t)(before - here) + (int64_t)(after - here)) >> 10;
    int64_t slope = ((int64_t)before - (int64_t)after) >> 10;
    int64_t bottom = here;

    lag *= LAG_ONE;
    if (before >= here && after >= here && bend > 0) {
        lag += slope * (apart * LAG_ONE / 2) / bend;
        bottom -= slope * slope / (8 * bend) * 1024;
    }
    if (bottom < 0)
        bottom = 0;
    return (struct valley){ lag, bottom * ONE / (int64_t)unlike };
}

/* `unlike`: the sum for a sound that has nothing to do with itself */
static struct valley sharpen_lag(int about, int reach, int apart,
                                 uint64_t unlike)
{
    int lag = about - reach > 1 ? about - reach : 1;
    int last = about + reach;
    uint64_t here = fine_difference_at(lag);
    uint64_t after = fine_difference_at(lag + 1);

    while (lag < last && after < here) {
        lag++;
        here = after;
        after = fine_difference_at(lag + 1);
    }
    return fit_valley(lag, apart < lag ? apart : 1, unlike);
}

static int longest_fine_lag(void)
{
    return PITCH_HISTORY - FINE_WINDOW - MOST_APART - 2 * REDUCTION;
}

static int times_lag(int times, int lag)
{
    return (times * lag + LAG_ONE / 2) / LAG_ONE;
}

/* The period may be a few times the lag found: where an overtone is stronger
 * than the note itself, the sound is nearly the same after one period of the
 * overtone */
static struct valley check_multiples(struct valley first, int apart,
                                     uint64_t unlike)
{
    struct valley best = first;

    for (int times = 2; times <= 4; times++) {
        int about = times_lag(times, first.lag);
        if (about > longest_fine_lag() || about > longest_lag() * REDUCTION)
            break;
        struct valley other = sharpen_lag(about, times, apart, unlike);
        if (other.depth + MUCH_BETTER < best.depth)
            best = other;
    }
    return best;
}

/* Or the lag is a few periods: one period of a high note lies between two
 * samples of the search, which then finds the first lag that fits */
static struct valley check_parts(struct valley first, uint64_t unlike)
{
    for (int parts = 4; parts >= 2; parts--) {
        int about = first.lag / LAG_ONE / parts;
        if (about < SHORTEST_LAG * REDUCTION)
            continue;
        struct valley other = sharpen_lag(about, 2, about / PERIOD_PARTS + 1,
                                          unlike);
        if (other.depth < first.depth + MUCH_BETTER)
            return other;
    }
    return first;
}

/* The more periods the lag spans, the less an error in it counts. Double
 * them while they fit; each step is found from the one before. */
static int64_t sharpen_period(int reduced_lag, int level, int *periods)
{
    uint64_t unlike = (uint64_t)2 * FINE_WINDOW * level * level;
    int apart = reduced_lag * REDUCTION / PERIOD_PARTS + 1;
    struct valley valley = sharpen_lag(reduced_lag * REDUCTION, REDUCTION + apart,
                                       apart, unlike);

    valley = check_parts(valley, unlike);
    valley = check_multiples(valley, apart, unlike);
    *periods = 1;
    while (times_lag(2, valley.lag) < longest_fine_lag()) {
        valley = sharpen_lag(times_lag(2, valley.lag), 2, apart,
                             unlike);
        *periods *= 2;
    }
    return valley.lag;
}

struct pitch pitch_detect(int quietest)
{
    int mean = history_mean(), periods;
    struct pitch pitch = { 0, history_level(mean) };

    if (pitch.level < quietest || pitch.level == 0)
        return pitch;
    reduce(mean);
    measure_unlikeness();
    int lag = find_period();
    if (lag == 0)
        return pitch;
    int64_t span = sharpen_period(lag, pitch.level, &periods);
    pitch.millihertz = (int64_t)rate * 1000 * LAG_ONE * periods / span;
    return pitch;
}
