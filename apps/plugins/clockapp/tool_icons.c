/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tool_icons.h"

static const struct ui_stroke stopwatch_strokes[] = {
    { 36, 26, 64, 26 }, { 64, 26, 84, 46 }, { 84, 46, 84, 74 },
    { 84, 74, 64, 94 }, { 64, 94, 36, 94 }, { 36, 94, 16, 74 },
    { 16, 74, 16, 46 }, { 16, 46, 36, 26 },     /* the case */
    { 40, 6, 60, 6 },                           /* the button */
    { 50, 60, 66, 44 },                         /* the hand */
};

/* A fuse, burning at its upper end */
static const struct ui_stroke timer_strokes[] = {
    { 8, 92, 20, 60 }, { 20, 60, 40, 42 }, { 40, 42, 62, 36 },
    { 80, 6, 80, 18 }, { 94, 32, 82, 32 }, { 92, 14, 86, 20 },
};

/* Two clocks side by side, and a button on each */
static const struct ui_stroke game_strokes[] = {
    { 6, 36, 94, 36 }, { 94, 36, 94, 88 }, { 94, 88, 6, 88 },
    { 6, 88, 6, 36 }, { 50, 36, 50, 88 },
    { 18, 20, 36, 20 }, { 64, 8, 82, 8 },
};

static const struct { const struct ui_stroke *strokes; int count; }
drawings[TOOL_COUNT] = {
    [TOOL_STOPWATCH] = { stopwatch_strokes, ARRAYLEN(stopwatch_strokes) },
    [TOOL_TIMER] = { timer_strokes, ARRAYLEN(timer_strokes) },
    [TOOL_GAME] = { game_strokes, ARRAYLEN(game_strokes) },
};

void tool_icon(struct rect r, enum tool tool, ui_color color)
{
    r = rect_centered(r, ui_metrics.icon, ui_metrics.icon);
    if (tool == TOOL_ALARMS)
        ui_icon(r, UI_ICON_BELL, color);
    else
        ui_strokes(r, drawings[tool].strokes, drawings[tool].count,
                   UI_SMALL ? 1 : 2, color);
}
