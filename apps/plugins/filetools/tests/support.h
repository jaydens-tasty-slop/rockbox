/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A card in a folder of the PC, and a player with a playlist. */
#ifndef FILETOOLS_TEST_SUPPORT_H
#define FILETOOLS_TEST_SUPPORT_H

#include "plugin.h"

void card_use(const char *folder);
/* Make a file of `size` bytes and the folders it is in */
void card_file(const char *path, int size);
void card_text(const char *path, const char *text);
void card_folder(const char *path);
void card_remove(const char *path);
/* What is open now, and the most folders there ever were at once */
int card_open_files(void), card_open_folders(void), card_most_folders(void);
/* Writing fails once so many bytes have been written; -1: never */
void card_set_room(int bytes);

/* A song's length is a second for each byte of its file, its album is the
 * folder's name; files that are missing or empty are no songs. */

/* The current playlist: songs[index] plays, and songs[first] is the first in
 * the order they play. playing: the audio is on. */
void player_set_playlist(const char *const *songs, int amount, int first,
                         int index, bool playing, int elapsed);

extern struct user_settings settings;
extern struct system_status status;

#endif
