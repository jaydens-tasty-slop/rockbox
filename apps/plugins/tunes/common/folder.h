/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The songs in the folder of the one that was opened, in the order they are
 * played. */
#ifndef TUNES_FOLDER_H
#define TUNES_FOLDER_H

#include "plugin.h"

/* Read the folder of `path` and make that file the present one */
void folder_read(const char *path, const char *const *extensions);
int folder_count(void);

/* By place in the alphabet */
const char *folder_name(int index);
int folder_present(void);
void folder_choose(int index);

/* The path of the present file, good until the next call */
const char *folder_path(void);

/* To the next (1) or the previous (-1) in playing order, around the ends.
 * false: it went around. */
bool folder_step(int by);
/* A new random order that starts with the present file, or the alphabet's */
void folder_shuffle(bool shuffled);

#endif
