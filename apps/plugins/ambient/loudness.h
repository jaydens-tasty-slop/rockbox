/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How loud the music is now, for scenes that breathe with it. */
#ifndef AMBIENT_LOUDNESS_H
#define AMBIENT_LOUDNESS_H

#include "plugin.h"

/* On some players a plugin takes the memory music needs */
#if !defined(HAVE_SHARED_CODEC_PLUGIN_BUFFER) || defined(SIMULATOR)
#define MUSIC_PLAYS_BESIDE 1
#else
#define MUSIC_PLAYS_BESIDE 0
#endif

/* With every tick of a scene */
void loudness_update(int elapsed);
/* 0: silence, or the user doesn't want it; 255: very loud. Never jumps. */
int loudness(void);

#endif
