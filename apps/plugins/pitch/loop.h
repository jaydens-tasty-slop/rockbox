/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A-B repeat: a part of the song, over and over, while the app is open */
#ifndef PITCH_LOOP_H
#define PITCH_LOOP_H

#include "player.h"

#define NO_MARK -1

enum mark { MARK_A, MARK_B, MARK_COUNT };

/* Look at the song: go back to A if it has passed B. The marks belong to
 * one song and go with it. Returns true if a mark changed. */
bool loop_poll(const struct song *song);

/* `position` moved to where the mark can be */
void loop_set(enum mark mark, int position, const struct song *song);
/* The same, where the song is now as the listener heard it */
void loop_mark_now(enum mark mark, const struct song *song);
void loop_clear(void);

int loop_mark(enum mark mark);          /* ms, or NO_MARK */
/* Something is repeated: from A, to B or else to the end */
bool loop_is_on(void);

#endif
