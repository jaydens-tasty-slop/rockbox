/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Looks for a song's lyrics file on the card. For /Music/Band/Song.mp3 in
 * /Music/Band, /Music/Band/Lyrics, /Music, /Music/Lyrics, / and /Lyrics, and
 * then the same below /Lyrics; under the file's name or the song's title. */
#ifndef LYRICS_FINDER_H
#define LYRICS_FINDER_H

#include "plugin.h"

enum file_type { FILE_LRC, FILE_LRC8, FILE_SNC, FILE_TXT, FILE_TYPES };
extern const char *const file_endings[FILE_TYPES];

/* FILE_TYPES: it is no lyrics file */
enum file_type file_type_of(const char *path);

enum finding { FINDING_ON, FINDING_FOUND, FINDING_NOTHING };

/* What it needs, aligned, until it has found something */
#define FINDER_MEMORY (3 * MAX_PATH + 16)
void finder_start(void *memory, const char *song_path, const char *song_title);
/* Look in the next folder: a slow card takes a moment for each */
enum finding finder_step(void);
const char *finder_file(void);

#endif
