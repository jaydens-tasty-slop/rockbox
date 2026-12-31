/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pictures of the four tools. */
#ifndef CLOCK_TOOL_ICONS_H
#define CLOCK_TOOL_ICONS_H

#include "lib/ui/ui.h"

enum tool { TOOL_ALARMS, TOOL_STOPWATCH, TOOL_TIMER, TOOL_GAME, TOOL_COUNT };

void tool_icon(struct rect r, enum tool tool, ui_color color);

#endif
