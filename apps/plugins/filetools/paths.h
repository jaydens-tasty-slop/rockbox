/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Paths, beside path_add() of the card walk and the library's path_name(). */
#ifndef FILETOOLS_PATHS_H
#define FILETOOLS_PATHS_H

#include "plugin.h"
#include "lib/folder_walk.h"

/* The folder `path` is in, without a slash at its end except for "/".
 * `folder` holds MAX_PATH bytes and may be `path` itself. */
void path_folder(char *folder, const char *path);
/* A path as playlists and checksum lists write it, from any computer:
 * relative to `folder` or not, with either slash and perhaps a drive.
 * false: it is empty or does not fit. */
bool path_resolve(char *path, const char *folder, const char *written);
/* `path` as it is written in a file in `folder`; NULL: it isn't below it */
const char *path_below(const char *path, const char *folder);
/* "Music/Album" for "/Music/Album/song.mp3", and "The card" for the root */
const char *path_folder_name(char *text, const char *path);

#endif
