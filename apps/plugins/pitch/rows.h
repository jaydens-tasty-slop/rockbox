/* SPDX-License-Identifier: GPL-2.0-or-later */
/* With keys, Up and Down change a value here, so Right and Left lead through
 * all rows of a screen: at a row's end on to the next, at its start back to
 * the one before. In Arabic and Hebrew Left leads on. */
#ifndef PITCH_ROWS_H
#define PITCH_ROWS_H

#include "lib/ui/ui.h"

/* A row's ids go up from `first`. `start` is the target one comes to: the last
 * of a row that isn't mirrored, if the screen is. */
struct key_row { int first, start; };

/* false: not used, the library does the rest (moves within
 * the row, and goes back from the first). */
bool rows_event(const struct key_row *rows, int count,
                const struct ui_event *event);

#endif
