/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How long a playlist plays, how much of it is left, and what that is in
 * songs and bytes. The current one is followed while the music plays. */
#ifndef FILETOOLS_SCREEN_PLAY_TIME_H
#define FILETOOLS_SCREEN_PLAY_TIME_H

#include "lib/ui/ui.h"

extern const struct ui_screen play_time_screen;

/* What it shows. false: there is no current playlist */
bool play_time_prepare_current(void);
/* `show_songs` is a row's: the songs' tags together. The file's size and
 * date are `info`'s. */
void play_time_prepare_file(const char *path, const struct dirinfo *info,
                            void (*show_songs)(const char *path));

#endif
