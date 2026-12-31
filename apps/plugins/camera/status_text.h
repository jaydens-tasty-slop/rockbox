/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the title bar says: how much still fits on the card, how long a video
 * is, or for a moment what has just happened. */
#ifndef CAMERA_STATUS_TEXT_H
#define CAMERA_STATUS_TEXT_H

#include "device.h"

#define STATUS_TEXT 40

/* Look at the card again: after something was written */
void status_look_at_card(void);
uint32_t status_free_kib(void);

/* Say this for a moment; it stays the caller's */
void status_say(const char *text);
/* true: the moment is over, so draw the title again */
bool status_has_changed(void);

void status_text(char text[STATUS_TEXT], enum camera_use use,
                 bool is_recording);

/* What pictures really take: better than a guess from their size */
void status_learn_photo(uint32_t bytes);
void status_learn_video(uint32_t bytes, int seconds);

#endif
