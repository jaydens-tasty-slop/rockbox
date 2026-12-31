/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tuner: what its screens share. */
#ifndef TUNER_H
#define TUNER_H

#include "lib/ui/ui.h"
#include "follower.h"
#include "notes.h"
#include "saved.h"

/* ---- listening and playing (tuner.c) ---- */

/* From a screen's tick(): true if `reading` has changed */
bool tuner_listen(void);
void tuner_gain_changed(void);

const struct instrument *tuner_instrument(void);
void tuner_set_instrument(int index);
/* The note as it is written for a transposing instrument. Strings keep the
 * names they are bought by. */
int tuner_written(int note);

/* Only one string is meant, whatever is heard; NO_STRING: the nearest */
#define NO_STRING (-1)
extern int locked_string;

/* The tone is of the locked string, else of the one heard last; without an
 * instrument it is saved.tone_note */
int tuner_tone_note(void);
bool tuner_tone_playing(void);
void tuner_play_tone(void);
void tuner_stop_tone(void);

/* ---- drawing ---- */

/* A note's name, as large as r allows (letters.c) */
void draw_note_name(struct rect r, struct note_name name, ui_color color);
/* The arc with the light on it, and the note below (gauge.c) */
void gauge_draw(struct rect r);
/* The light runs to where `reading` says */
void gauge_follow(void);

extern const struct ui_screen tuner_screen, options_screen;

#endif
