/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where the sound comes from: the music, or the radio */
#ifndef VISUALIZER_SOURCE_H
#define VISUALIZER_SOURCE_H

#include "plugin.h"

enum source_state {
    SOURCE_NOTHING,                     /* there is nothing to show */
    SOURCE_PAUSED,
    SOURCE_PLAYING,
};

/* Does nothing when it is open */
void source_open(void);
void source_close(void);
/* Bring the samples up to this moment; `elapsed` ticks since the last call */
enum source_state source_update(int elapsed);
unsigned source_rate(void);             /* frames a second */
const char *source_title(void);
const char *source_detail(void);        /* the artist, or "" */

#ifdef SIMULATOR
void sim_play_test_music(void);         /* source_sim.c */
#endif

#endif
