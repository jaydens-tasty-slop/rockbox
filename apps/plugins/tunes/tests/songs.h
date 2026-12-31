/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Songs that the tests write themselves, byte by byte */
#ifndef TEST_SONGS_H
#define TEST_SONGS_H

#include "plugin.h"

struct song_file { uint8_t bytes[100000]; int size; };

void put_byte(struct song_file *file, int value);
void put_text(struct song_file *file, const char *text, int size);
void put_big(struct song_file *file, uint32_t value, int bytes);
void put_little(struct song_file *file, uint32_t value, int bytes);

/* ---- MIDI ---- */

void midi_begin(struct song_file *file, int tracks, int division);
void midi_track(struct song_file *file);
void midi_end_track(struct song_file *file);
/* An event `ticks` after the one before, of up to three bytes; -1: none */
void midi_event(struct song_file *file, int ticks, int status, int data1,
                int data2);
void midi_tempo(struct song_file *file, int ticks, int microseconds);
void midi_text(struct song_file *file, int ticks, int kind, const char *text);

/* ---- a module of ProTracker: 4 channels, 64 rows a pattern ---- */

#define MOD_ROWS 64

/* An empty song that plays these patterns; its only sample is a square wave
 * that repeats */
void mod_begin(struct song_file *file, const char *title,
               const uint8_t *order, int positions);
/* `period`: 428 is a C; 0: no note. `effect`: 0xF06 is F06. */
void mod_cell(struct song_file *file, int pattern, int row, int channel,
              int period, int effect);

/* ---- one song each of Scream Tracker, FastTracker and Impulse Tracker ---- */

void s3m_song(struct song_file *file);  /* 64 rows; the tempo is 128 from
                                         * the second on */
void xm_song(struct song_file *file);   /* 4 rows of 3 ticks, played 3 times */
void it_song(struct song_file *file);   /* 4 rows of 3 ticks */
/* Puts the song into a package of the game Unreal; `kind`: "XM", ... */
void pack_song(struct song_file *file, const char *kind);

#endif
