/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A sound output that plays as fast as it can and writes down at which frame
 * each click began. It takes click.c's place. */
#ifndef TEST_OUTPUT_H
#define TEST_OUTPUT_H

#include "../click.h"
#include "../engine.h"

struct click { long frame; enum click_kind kind; int gain; };

#define MAX_CLICKS 100000
extern struct click clicks[MAX_CLICKS];
extern int click_count;

/* Nothing has been played yet; clicks are at full loudness */
void output_reset(unsigned rate);
/* Play that much, or until the engine has no more */
void output_play(double seconds);
/* The frames the engine has made since output_reset() */
long output_frame(void);
/* Another sound takes the channel, for some seconds */
void output_take_channel(double seconds);
/* Music at this rate begins */
void output_change_rate(unsigned rate);

/* What the metronome beats: one part without an end, at a tempo by hand */
void beat_by_hand(int beats, int unit, enum division division,
                  const char *pattern, int tempo);

#endif
