/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "groove.h"

/* Steps between these lengths can be danced */
#define SHORTEST_STEP   (HZ * 34 / 100)
#define LONGEST_STEP    (HZ * 9 / 10)
#define USUAL_STEP      (HZ * 52 / 100)

static long last_step;
static int step_length = USUAL_STEP;
static int average;                     /* of the loudness, times 16 */

bool music_is_playing(void)
{
    int status = rb->audio_status();

    return (status & AUDIO_STATUS_PLAY) && !(status & AUDIO_STATUS_PAUSE);
}

/* Is it much louder now than it has been? */
static bool is_accent(void)
{
    static struct pcm_peaks peaks;

    rb->mixer_channel_calculate_peaks(PCM_MIXER_CHAN_PLAYBACK, &peaks);
    int loudness = MAX(peaks.left, peaks.right);
    bool accent = loudness > 500 && loudness * 16 > average * 5 / 4;

    average += (loudness * 16 - average) / 8;
    return accent;
}

/* On an accent, or when the last steps make one due: some music is equally
 * loud all the time */
bool groove_step(long now)
{
    int since = now - last_step;
    bool accent = is_accent() && since >= MAX(step_length * 7 / 10,
                                              SHORTEST_STEP);

    if (!accent && since < step_length * 23 / 20)
        return false;
    if (accent && since <= LONGEST_STEP)
        step_length += (since - step_length) / 3;
    last_step = now;
    return true;
}
