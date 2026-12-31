/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Writes the lyrics' new times to the card. */
#ifndef LYRICS_SAVE_H
#define LYRICS_SAVE_H

#include "plugin.h"

/* Would it take the place of a file other than the one they are from? */
bool save_replaces_another(void);
/* The times as they are in `lyrics`, all of them `later` ms later. The file
 * they came from is replaced once the new one is complete; text without
 * times and a song's tag stay, and a .lrc file is written beside them. The
 * lyrics are read again then. false: the old file is as it was. */
bool save_lyrics(int later);
/* The same, asking first if it replaces another file, and saying how it
 * went */
void save_lyrics_asking(int later);

#endif
