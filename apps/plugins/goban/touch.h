/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fingers: a tap on the board moves the cursor there, one on the cursor
 * plays. Below the board are keys for the moves back and forward, the menu
 * and the tools (the context menu). */
#ifndef GOBAN_TOUCH_H
#define GOBAN_TOUCH_H

#include "plugin.h"
#include "goban.h"

#ifdef GBN_TOUCH
void draw_touch_keys (void);

/* A touch event of the point mode to the button it stands for, or
 * BUTTON_NONE */
int touch_button (int btn);
#endif

#endif
