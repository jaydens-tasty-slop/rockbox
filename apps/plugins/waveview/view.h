/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which part of the recording shows, and the marker in it. Numbers only. */
#ifndef WAVEVIEW_VIEW_H
#define WAVEVIEW_VIEW_H

#include "wave.h"

struct view {
    int width;                          /* columns on the screen */
    int zoom;                           /* 0: all of it; each next one twice
                                         * as close */
    uint32_t scale;                     /* frames in a column */
    uint32_t first;                     /* the leftmost column */
    uint32_t marker;                    /* a frame */
};

void view_reset(struct view *view, const struct wave *wave, int width);
bool view_can_zoom_in(const struct view *view);
/* `x` keeps its place on the screen */
void view_zoom(struct view *view, const struct wave *wave, int steps, int x);
void view_scroll_to(struct view *view, const struct wave *wave, int64_t first);
/* So many columns to the right, with the view following */
void view_move_marker(struct view *view, const struct wave *wave, int columns);
/* Scroll, if need be, so that the marker shows */
void view_show_marker(struct view *view, const struct wave *wave);

uint32_t view_frame(const struct view *view, const struct wave *wave, int x);
/* The column of a frame: outside 0..width - 1 it doesn't show */
int64_t view_x(const struct view *view, uint32_t frame);

#endif
