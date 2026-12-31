/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The player's side: how the sound is changed, and the song that plays */
#ifndef PITCH_PLAYER_H
#define PITCH_PLAYER_H

#include "plugin.h"
#include "tuning.h"

/* While the app is open changes are heard sooner, at the cost of a smaller
 * reserve of sound */
void player_open(void);
void player_close(void);

struct tuning player_get(void);
void player_set(const struct tuning *tuning);

/* Time stretch is a setting, and off at first. Turning it on takes memory
 * from the music's buffer; false: there wasn't enough. */
bool player_can_stretch(void);
bool player_allow_stretch(bool allow);

/* The player's settings for this screen */
bool player_shows_semitones(void);
void player_show_semitones(bool show);
/* Keep these, and whether the two are apart. It writes the settings only if
 * something is new. */
void player_save_settings(bool apart);

struct song {
    bool is_there, is_paused;
    int position, length;               /* ms */
    uint32_t id;                        /* another for another song */
    char title[64];
};
void song_read(struct song *song);
void song_seek(int position);
void song_pause(bool pause);

#endif
