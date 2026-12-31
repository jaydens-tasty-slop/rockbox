/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The mouse. With touch: a pad (a tap clicks, a tap and then a drag drags), a
 * strip that scrolls, and two buttons. With keys: the four move, Select
 * clicks. */
#ifndef REMOTE_TOUCHPAD_H
#define REMOTE_TOUCHPAD_H

#include "lib/ui/ui.h"

void touchpad_draw(struct rect area);
bool touchpad_event(const struct ui_event *event);
void touchpad_tick(void);
bool touchpad_contains(int x, int y);   /* the pad or its strip */
void touchpad_release(void);            /* no button is held any more */

#endif /* REMOTE_TOUCHPAD_H */
