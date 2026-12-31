/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "loudness.h"
#include "motion.h"
#include "state.h"

#define RISE_TIME (HZ / 5)
#define FALL_TIME (HZ * 3 / 2)

static int smoothed;                    /* 0..255, times 256 */

/* The peak's height, on a scale nearer to what is heard: 0..255 */
static int peak_now(void)
{
#if MUSIC_PLAYS_BESIDE
    struct pcm_peaks peaks;

    if (!state.follows_music || rb->mixer_channel_status(
            PCM_MIXER_CHAN_PLAYBACK) != CHANNEL_PLAYING)
        return 0;
    rb->mixer_channel_calculate_peaks(PCM_MIXER_CHAN_PLAYBACK, &peaks);
    int peak = MIN(MAX(peaks.left, peaks.right) >> 7, 255);
    return 255 - (255 - peak) * (255 - peak) / 255;
#else
    return 0;
#endif
}

void loudness_update(int elapsed)
{
    int target = peak_now() * 256;
    int time = target > smoothed ? RISE_TIME : FALL_TIME;

    smoothed += (target - smoothed) * MIN(elapsed, time) / time;
}

int loudness(void)
{
    return smoothed / 256;
}
