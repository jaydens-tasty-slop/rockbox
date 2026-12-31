/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Rockbox's database knows about the music and what was played. */
#ifndef PLAYERINFO_LISTENING_H
#define PLAYERINFO_LISTENING_H

#include "plugin.h"

#define MOST_PLAYED_COUNT 10

struct listening {
    int tracks, artists, albums;
    uint32_t music_seconds;     /* all tracks, each once */
    int tracks_played;          /* at least once */
    uint32_t plays;
    uint32_t played_seconds;
    int most_played_count;
    struct played_track {
        uint32_t plays;
        char title[48];
        char artist[32];
    } most_played[MOST_PLAYED_COUNT];
};

enum listening_state {
    LISTENING_NO_DATABASE,      /* this player's Rockbox has none */
    LISTENING_NOT_BUILT,
    LISTENING_READY,
};
enum listening_state listening_state(void);
/* Does Rockbox keep count of what is played? */
bool listening_plays_are_counted(void);

void listening_start(struct listening *listening);
/* false: finished */
bool listening_step(void);
void listening_stop(void);
/* 0..1000 */
int listening_progress(void);

#endif
