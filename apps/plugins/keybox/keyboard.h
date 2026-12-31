/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A small keyboard for a password, on which nothing shows what was typed. It
 * has every ASCII character. */
#ifndef KEYBOX_KEYBOARD_H
#define KEYBOX_KEYBOARD_H

#include "lib/ui/ui.h"

#define KEYBOARD_FIRST_ID 100           /* it has 50 from there on */

/* Letters again, with the focus in their middle */
void keyboard_begin(void);
void keyboard_draw(struct rect r);

enum { KEYBOARD_NONE, KEYBOARD_DELETE = -1, KEYBOARD_DONE = -2 };
/* What the target typed: a character, or one of those. NONE: the keys are
 * others now, or it isn't one of them. */
int keyboard_key(int target);

#endif
