/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "player.h"
#include "lib/ui/ui_path.h"

void player_open(void)
{
    rb->pcmbuf_set_low_latency(true);
}

void player_close(void)
{
    rb->pcmbuf_set_low_latency(false);
}

/* ---- speed and pitch ---- */

bool player_can_stretch(void)
{
    return rb->dsp_timestretch_available();
}

struct tuning player_get(void)
{
    struct tuning tuning = { .pitch = rb->sound_get_pitch() };
    int stretch = player_can_stretch() ? rb->dsp_get_timestretch() : NORMAL;

    tuning.speed = speed_from_stretch(tuning.pitch, stretch);
    tuning.apart = player_can_stretch() &&
                   (rb->global_settings->pitch_mode_timestretch ||
                    stretch != NORMAL);
    return tuning;
}

void player_set(const struct tuning *tuning)
{
    rb->sound_set_pitch(tuning->pitch);
    if (player_can_stretch())
        rb->dsp_set_timestretch(tuning_stretch(tuning));
}

bool player_allow_stretch(bool allow)
{
    if (!allow && player_can_stretch())
        rb->dsp_set_timestretch(NORMAL);
    rb->dsp_timestretch_enable(allow);
    /* the memory may take the music a moment to give */
    for (int tries = 0; allow && !player_can_stretch() && tries < 10; tries++)
        rb->sleep(HZ / 10);

    return player_can_stretch() == allow;
}

/* ---- the settings ---- */

static bool semitones_are_new;

bool player_shows_semitones(void)
{
    return rb->global_settings->pitch_mode_semitone;
}

void player_show_semitones(bool show)
{
    rb->global_settings->pitch_mode_semitone = show;
    semitones_are_new = true;
}

void player_save_settings(bool apart)
{
    struct user_settings *settings = rb->global_settings;
    bool stretch = settings->timestretch_enabled || player_can_stretch();

    if (!semitones_are_new && settings->pitch_mode_timestretch == apart &&
        settings->timestretch_enabled == stretch)
        return;
    settings->pitch_mode_timestretch = apart;
    settings->timestretch_enabled = stretch;
    semitones_are_new = false;
    rb->settings_save();
}

/* ---- the song ---- */

void song_read(struct song *song)
{
    const struct mp3entry *track = rb->audio_current_track();
    int status = rb->audio_status();
    const char *name;

    memset(song, 0, sizeof(*song));
    if (!(status & AUDIO_STATUS_PLAY) || !track || track->length == 0)
        return;
    name = track->title ? track->title : path_name(track->path);
    song->is_there = true;
    song->is_paused = status & AUDIO_STATUS_PAUSE;
    song->position = track->elapsed;
    song->length = track->length;
    song->id = rb->crc_32(track->path, rb->strlen(track->path), 0xffffffff);
    rb->strlcpy(song->title, name, sizeof(song->title));
}

void song_seek(int position)
{
    rb->audio_ff_rewind(position);
}

void song_pause(bool pause)
{
    if (pause)
        rb->audio_pause();
    else
        rb->audio_resume();
}
