/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PLAYER_STUB_H
#define PLAYER_STUB_H

#include "plugin.h"

/* What the player was told */
extern struct player_stub {
    int pitch, stretch;                 /* 10000: normal */
    bool can_stretch, has_no_memory;
    int status;                         /* AUDIO_STATUS_PLAY... */
    struct mp3entry track;
    int seeks;                          /* how often it was */
    char said[80];                      /* on the screen, the last */
} player;

/* Nothing plays, all is normal, and time stretch is on or off */
void player_reset(bool can_stretch);
void player_wait(int milliseconds);     /* while nothing else happens */

#endif
