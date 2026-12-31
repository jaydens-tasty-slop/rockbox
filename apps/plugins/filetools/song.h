/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the core reads from a song's file. It is large, so there is one for
 * the whole app: it is the song read last. */
#ifndef FILETOOLS_SONG_H
#define FILETOOLS_SONG_H

#include "plugin.h"

extern struct mp3entry song;

/* false: it is no song that can be played, or can't be read */
bool song_read(const char *path);

#endif
