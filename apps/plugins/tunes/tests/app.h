/* SPDX-License-Identifier: GPL-2.0-or-later */
/* In the place of the app around a format: files that are only in memory, and
 * the format's functions to call. */
#ifndef TEST_APP_H
#define TEST_APP_H

#include "../common/format.h"

#define TEST_RATE 44100

/* What plugin_start() gave to tunes_run(). app_start() gives it `memory`
 * bytes, and calls it once. */
extern const struct format *format;
extern const struct ui_text_table tunes_texts;  /* in the format */
void app_start(size_t memory);
void app_stop(void);

/* A file on the card, until there is another; the data stays the caller's */
void app_put_file(const char *path, const void *data, size_t size);
void app_remove_files(void);
int app_open_files(void);
/* Bytes that libmikmod has taken and not given back */
size_t app_memory_in_use(void);
void app_limit_memory(size_t bytes);

/* Open "/song" with these bytes. 0, or what the user is told */
ui_text_id app_open_song(const void *data, size_t size, struct song *song);

/* Play on; returns the milliseconds until the song ended, or `most` */
long app_play(long most);
/* What app_play() made last, of its left side; no more than a minute is
 * kept */
extern int16_t app_sound[60 * TEST_RATE];
int app_loudest(int from, int to);      /* ms */
/* When it is first loud after a time, in ms; -1: never */
double app_next_sound(double after);
/* In Hz, from a tenth of a second there */
double app_pitch(int from);

/* What the format says it plays now */
struct moment app_moment(void);

#endif
