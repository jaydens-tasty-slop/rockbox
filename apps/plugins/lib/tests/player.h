/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A player with the card of card.h: the calls that a plugin has, which can
 * fail, and starts, each of them a process of its own. */
#ifndef PLAYER_H
#define PLAYER_H

#include "plugin.h"
#include "card.h"

/* of dir.h, whose folders plugin.h replaces */
int rbfs_mkdir(const char *path);
bool rbfs_dir_exists(const char *path);

extern long calls;                      /* since the start */
extern struct calls failing_calls;
extern struct calls bad_writes;         /* these say that all is well */
extern int files_left, open_files, most_open;

/* Start the player and do the step; the power goes at that write, or -1.
 * Returns what the step did, if it came to its end; `writes`: how many it
 * took. A step that crashes ends the test: most callers don't look at what
 * comes back, and to them it would be one more power cut. */
#define CHILD_NO_CARD 70
#define SANITIZER_FAULT 99              /* ../../testing/tests.make sets it */
int in_child(int (*step)(void), long cut_at, long *writes);

#endif
