/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include "follower.h"
#include "notes.h"

#define KEPT            5       /* readings the middle one is taken of */
#define NEEDED          2       /* before anything is shown */
#define MISSES_TO_REST  4       /* readings without a pitch: it is over */
/* Another note is shown once the pitch is this far from the present one, so
 * that a pitch between two doesn't flicker */
#define NOTE_REACH      (SEMITONE * 60 / 100)
/* In tune within 3 cents, and still when it drifts to 5 */
#define RIGHT           30
#define STILL_RIGHT     50
#define RIGHT_READINGS  4       /* one after another */

struct reading reading = { .note = NO_NOTE };

static int pitches[KEPT];       /* the last ones, newest first */
static int kept, misses, right_readings;

void follower_reset(void)
{
    kept = misses = right_readings = 0;
    reading = (struct reading){ .note = NO_NOTE };
}

static void keep(int pitch)
{
    /* another string: the old readings have nothing to say */
    if (kept > 0 && abs(pitch - pitches[0]) > 2 * SEMITONE)
        kept = 0;
    for (int i = KEPT - 1; i > 0; i--)
        pitches[i] = pitches[i - 1];
    pitches[0] = pitch;
    if (kept < KEPT)
        kept++;
}

/* How many of the kept ones are below one of them */
static int rank(int index)
{
    int below = 0;

    for (int i = 0; i < kept; i++)
        if (pitches[i] < pitches[index] ||
            (pitches[i] == pitches[index] && i < index))
            below++;
    return below;
}

static int middle_pitch(void)
{
    for (int i = 0; i < kept; i++)
        if (rank(i) == kept / 2)
            return pitches[i];
    return pitches[0];
}

static int nearest_note(int pitch)
{
    bool near_present = reading.note != NO_NOTE &&
                        abs(pitch - reading.note * SEMITONE) < NOTE_REACH;

    return near_present ? reading.note : (pitch + SEMITONE / 2) / SEMITONE;
}

static void judge(void)
{
    int limit = reading.in_tune ? STILL_RIGHT : RIGHT;

    right_readings = abs(reading.off) <= limit ? right_readings + 1 : 0;
    if (right_readings >= RIGHT_READINGS)
        reading.in_tune = true;
    else if (right_readings == 0)
        reading.in_tune = false;
}

void follower_hear(int pitch, int millihertz, int wanted)
{
    misses = 0;
    keep(pitch);
    if (kept < NEEDED)
        return;

    int middle = middle_pitch();
    int note = wanted == NO_NOTE ? nearest_note(middle) : wanted;
    if (note != reading.note) {
        right_readings = 0;
        reading.in_tune = false;
    }
    reading.note = note;
    reading.off = middle - note * SEMITONE;
    reading.millihertz = millihertz;
    reading.sounding = true;
    judge();
}

void follower_miss(void)
{
    if (++misses < MISSES_TO_REST)
        return;
    kept = 0;
    right_readings = 0;
    reading.sounding = false;
}
