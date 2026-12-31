/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the screens of Lyrics open each other, and what they share. */
#ifndef LYRICS_APP_H
#define LYRICS_APP_H

#include "follows_music.h"
#include "song.h"
#include "lang.h"
#include "lib/ui/ui.h"
#include "plugintexts/lyrics.h"

/* One of these two is at the bottom of the stack: it depends on whether a
 * song plays */
extern const struct ui_screen read_screen;
extern struct ui_screen follow_screen;  /* keep_awake is the user's */

/* These come on top of follow_screen, and save when they are left */
void timing_open(void);
void tap_open(void);
/* The app has to leave: save what can be saved without a question */
void timing_abandon(void);
void tap_abandon(bool can_ask);

/* A song plays, or is paused (never on some players: follows_music.h) */
bool lyrics_song_plays(void);
/* follow_screen in place of read_screen: a song plays now */
void lyrics_follow(void);
/* The song goes on: here, or on Now Playing where it can't play here */
void lyrics_play(void);
extern const ui_text_id lyrics_play_label;
/* Where it can't play here: the text about it, the first time only. Else 0. */
int lyrics_first_notice(void);

/* The app's menu. Returns the one of the screen's own `actions` that was
 * chosen, or -1. The lyrics may have to be loaded again after it. */
int lyrics_menu(const char *const *actions, int action_count);

/* What a screen shows as long as there are no lyrics */
void lyrics_draw_missing(struct rect area);

#endif
