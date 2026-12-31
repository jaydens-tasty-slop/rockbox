/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The recording as music */
#ifndef WAVEVIEW_PLAYING_H
#define WAVEVIEW_PLAYING_H

#include "plugin.h"

enum play_state {
    PLAY_NOTHING,                       /* or something else */
    PLAY_ON, PLAY_PAUSED,
};
enum play_state playing_state(void);
/* Where it is, in milliseconds */
uint32_t playing_position(void);

/* Play the recording from there. It may ask whether the playlist can go.
 * Where a plugin and the music can't run together, the app has to end, with
 * PLUGIN_GOTO_WPS, for the music to start: then it returns true. */
bool playing_start(uint32_t milliseconds);
void playing_pause(void);

#endif
