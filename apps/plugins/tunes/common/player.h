/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The sound: a thread makes it ahead of time into a ring of buffers, and the
 * mixer takes it from there. Everything here is called by the screens. */
#ifndef TUNES_PLAYER_H
#define TUNES_PLAYER_H

#include "format.h"

/* Takes the audio buffer, which stops the music. false: no memory. */
bool player_start(const struct format *format);
/* Leaves the sound settings as they were. Safe to call twice. */
void player_stop(void);

/* 0, or the text that says why not. The song begins paused. */
ui_text_id player_open(const char *path);
void player_close(void);
bool player_has_song(void);
const struct song *player_song(void);

void player_play(bool play);
bool player_is_playing(void);
void player_seek(long time);
void player_set_loop(bool loops);
/* The song was heard to its end */
bool player_has_ended(void);

/* What is heard now */
struct moment player_moment(void);
/* false: the sound is close to running out, so don't draw */
bool player_is_ahead(void);

/* Channels: the user's choice of which are heard */
bool player_is_muted(int channel);
void player_toggle_mute(int channel);
/* Only this one, or all again if it is the only one already */
void player_toggle_solo(int channel);
bool player_any_muted(void);

#endif
