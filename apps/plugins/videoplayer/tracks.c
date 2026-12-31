/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: which sound and captions play.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "player.h"
#include "sound.h"
#include "subs.h"
#include "videoplayer.h"

/* The sound's ring, which also holds MPEG audio's decoder stack and part
 * queue (sound.c). A Bluetooth sink takes its latency's worth (250 ms) at
 * once when the sound starts or resumes; a ring shorter than that plays
 * a short silence there. The Lark players have the memory for ~500 ms at
 * 44.1 kHz; the YP3's arena does not. */
#if CONFIG_CPU == LARK
#define RING_SIZE       (128 * 1024)
#else
#define RING_SIZE       (32 * 1024)
#endif
#define RING_MIN        (8 * 1024)

int audio_track;
static void *audio_ring, *audio_work;
static size_t audio_ring_size, audio_work_max;

/* choice: a caption choice's number, -1: off */
void label_captions(int choice, char *buf, size_t size)
{
    if (choice >= 0)
        subs_label(choice, buf, size);
    else
        rb->strlcpy(buf, "Off", size);
}

void label_audio(char *buf, size_t size)
{
    if (audio_track < 0)
        rb->strlcpy(buf, "None", size);
    else
        demux_track_label(&movie.tracks[audio_track], buf, size);
    if (!*buf)
        rb->strlcpy(buf, movie.tracks[audio_track].codec, size);
}

static int audio_tracks(int *list)
{
    int count = 0;
    for (int i = 0; i < movie.ntracks; i++)
        if (movie.tracks[i].type == TRACK_AUDIO && movie.tracks[i].supported)
            list[count++] = i;
    return count;
}

/* No audio track plays: say so, if there is one */
static void toast_no_sound(void)
{
    for (int i = 0; i < movie.ntracks; i++)
    {
        const struct track *track = &movie.tracks[i];
        if (track->type == TRACK_AUDIO)
        {
            char text[48];
            rb->snprintf(text, sizeof(text), "No sound: %s",
                         codec_name(track));
            osd_toast(text);
            break;
        }
    }
}

/* The sound: the default track, else the first that plays */
void setup_audio(void)
{
    int tracks[MAX_TRACKS];
    int count = audio_tracks(tracks);
    int chosen = -1;
    size_t work = 0;

    audio_track = -1;
    for (int i = 0; i < count; i++)
    {
        work = MAX(work, sound_work_size(&movie.tracks[tracks[i]].audio));
        if (chosen < 0 || movie.tracks[tracks[i]].is_default)
            chosen = tracks[i];
    }
    if (chosen < 0)
    {
        toast_no_sound();
        return;
    }
    audio_work_max = work;
    audio_work = player_alloc(work);
    audio_ring_size = MIN(largest_free(), RING_SIZE);
    audio_ring = player_alloc(audio_ring_size);
    if (!audio_work || !audio_ring || audio_ring_size < RING_MIN ||
        !sound_init(&movie.tracks[chosen].audio, audio_ring, audio_ring_size,
                    audio_work, work))
    {
        osd_toast("Not enough memory for the sound");
        return;
    }
    audio_track = chosen;
}

static bool set_audio_track(int track)
{
    const struct aformat *format = &movie.tracks[track].audio;

    if (track == audio_track)
        return true;
    if (audio_track >= 0)
        sound_close();
    audio_track = -1;
    if (!sound_init(format, audio_ring, audio_ring_size, audio_work,
                    audio_work_max))
    {
        osd_toast("Not enough memory for that sound");
        return true;
    }
    audio_track = track;
    demux_stream_init(&movie, &audio_stream, audio_stream.fd, track);
    return restart_at(playback.pos);
}

/* The next captions (direction 1) or the ones before (-1): off, then each
 * choice. Returns the choice, -1: off. */
int next_captions(int direction)
{
    const int count = subs_count() + 1;
    const int choice = step_choice(subs_selected() + 1, direction, count) - 1;

    subs_select(choice, playback.pos);
    settings.captions = choice >= 0;
    return choice;
}

bool has_audio_choice(void)
{
    int tracks[MAX_TRACKS];
    return audio_tracks(tracks) > 1;
}

/* The next audio track or the one before. Returns false if the video can't
 * go on. */
bool next_audio(int direction)
{
    int tracks[MAX_TRACKS];
    const int count = audio_tracks(tracks);
    int current = 0;

    while (current < count && tracks[current] != audio_track)
        current++;
    return set_audio_track(tracks[step_choice(current, direction, count)]);
}
