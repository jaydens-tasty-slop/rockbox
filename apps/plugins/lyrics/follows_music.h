/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LYRICS_FOLLOWS_MUSIC_H
#define LYRICS_FOLLOWS_MUSIC_H

#include "config.h"

/* On a player whose plugins and decoders share memory the music stops when a
 * plugin starts, so there is nothing to follow and Lyrics only reads. The
 * files that SOURCES has under this are not built there. The simulator has
 * them for its screen size, with a clock in place of the song
 * (song_sim.c). */
#if !defined(HAVE_SHARED_CODEC_PLUGIN_BUFFER) || defined(SIMULATOR)
#define FOLLOWS_MUSIC 1
#else
#define FOLLOWS_MUSIC 0
#endif

#endif
