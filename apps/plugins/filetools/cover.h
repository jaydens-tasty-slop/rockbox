/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A song's album art, small. It stays in the plugin buffer: the app says
 * .uses_plugin_buffer, and has texts. */
#ifndef FILETOOLS_COVER_H
#define FILETOOLS_COVER_H

#include "lib/ui/ui.h"

/* Load it for the song in song.h: from its file, or else from its folder,
 * at most `side` pixels wide and high */
void cover_load(int side);
void cover_forget(void);
/* false: there is none to draw */
bool cover_draw(struct rect r);
/* "In the file: JPEG, 43 KB", "cover.jpg" or "None", in the player's
 * language; "" on a player that can't tell. For draw(). */
const char *cover_describe(void);

#endif
