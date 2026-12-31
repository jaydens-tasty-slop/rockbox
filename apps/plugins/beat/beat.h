/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Metronome: what its screens share. */
#ifndef BEAT_H
#define BEAT_H

#include "lib/ui/ui.h"
#include "engine.h"
#include "saved.h"
#include "tempo_file.h"

/* ---- the metronome (beat.c) ---- */

/* What is played: the rhythm in the settings, or a track file's parts */
void metronome_start(void);
void metronome_stop(void);
void metronome_toggle(void);

int metronome_tempo(void);
/* By hand: it also ends a practice */
void metronome_set_tempo(int tempo);
void metronome_tap(void);
/* settings.rhythm was changed, or replaced */
void metronome_rhythm_changed(void);
void metronome_start_practice(void);
bool metronome_practising(void);
/* From settings to the engine */
void metronome_sound_changed(void);

/* The part that is heard, or that would come next; and its beat */
const struct part *metronome_part(void);
struct position metronome_position(void);

/* Every screen's enter(): the light stays on while it beats */
void metronome_keep_light(void);

/* ---- screens ---- */

extern const struct ui_screen main_screen, track_screen, meter_screen,
                              practice_screen, presets_screen, sound_screen,
                              big_screen;

extern struct track track;
extern char track_name[48];             /* the file's, without path and .tempo */

/* ---- pieces of screens ---- */

/* The light that hops from beat to beat (stage.c) */
void stage_draw(struct rect r);
/* The colour behind it, which flashes with the beat */
ui_color stage_background(ui_color at_rest);

/* A row with a label at its left; returns the place for the control */
struct rect labelled_row(struct rect r, const char *label);

#endif
