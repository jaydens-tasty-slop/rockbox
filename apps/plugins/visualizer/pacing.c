/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pacing.h"
#include "lib/ui/ui.h"

#define FIRST_RETRY     2               /* seconds until a faster rate is */
#define LONGEST_RETRY   32              /* tried again; doubled each time */

/* Not below 15 frames a second: there a screen lets the CPU slow down, and
 * then it stays slow */
static const uint8_t ticks_a_frame[] = { 3, 4, 5, 6 };

static int pace;                        /* index into ticks_a_frame */
static int frames, ticks;               /* since the last decision */
static int calm_seconds, retry_after = FIRST_RETRY;

static void change_pace(int change)
{
    pace += change;
    calm_seconds = 0;
    ui_log("pace %d ticks a frame", ticks_a_frame[pace]);
}

static bool late(void)
{
    int wanted = frames * ticks_a_frame[pace];

    return ticks > wanted + wanted / 4;
}

static void decide(void)
{
    if (late()) {
        if (pace < (int)ARRAYLEN(ticks_a_frame) - 1)
            change_pace(1);
        retry_after = MIN(retry_after * 2, LONGEST_RETRY);
    } else if (pace > 0 && ++calm_seconds >= retry_after)
        change_pace(-1);
}

void pacing_restart(void)
{
    pace = calm_seconds = 0;
    retry_after = FIRST_RETRY;
    pacing_interrupted();
}

void pacing_frame(int elapsed)
{
    frames++;
    ticks += elapsed;
    if (ticks < HZ)
        return;
    decide();
    pacing_interrupted();
}

void pacing_interrupted(void)
{
    frames = ticks = 0;
}

int pacing_rate(void)
{
    return HZ / ticks_a_frame[pace];
}
