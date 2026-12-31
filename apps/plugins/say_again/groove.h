/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Finds something to dance to in the music that plays. */
#ifndef SAY_AGAIN_GROOVE_H
#define SAY_AGAIN_GROOVE_H

#include "plugin.h"

bool music_is_playing(void);
/* While it plays, many times a second: true on a beat */
bool groove_step(long now);

#endif
