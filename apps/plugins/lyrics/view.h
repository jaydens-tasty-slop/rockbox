/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The lyrics on the screen: following the song, looked around in, or read.
 * This file knows where each line is and moves them; the screens say when
 * and handle the user. */
#ifndef LYRICS_VIEW_H
#define LYRICS_VIEW_H

#include "loader.h"
#include "lib/ui/ui.h"

/* What was set for text without times is over */
void view_new_lyrics(void);
/* New lyrics, or another size or setting: break them into rows. `area` is
 * the part of the screen they get. */
void view_open(struct rect area);
/* The same for reading, with no song: all lines are alike, from the top */
void view_open_to_read(struct rect area);

/* ---- following ---- */

/* The song is at this time (ms). Call it with every tick; it asks for what
 * changed to be drawn. `is_playing`: time goes on. */
void view_set_time(int32_t time, bool is_playing);
/* The ticks a second it needs now */
int view_tick_rate(void);
/* The line that is on, or -1 */
int view_current_line(void);
/* Tap along: this line is in the middle whatever the time; -1: no more */
void view_hold_line(int line);
/* Text without times: how fast it goes, percent of what ends with the
 * song */
int view_speed(void);
void view_set_speed(int percent);

/* ---- looking around ---- */

bool view_is_looking(void);
/* Move by this many pixels, up if positive. Timed lyrics stay there until
 * view_return(); text without times goes on from there. */
void view_scroll(int pixels);
/* The same with a key, gliding there */
void view_scroll_rows(int rows);
/* After the finger lifted, at this speed (pixels a second, down is
 * positive) */
void view_fling(int velocity);
/* With keys: mark the line above or below, step -1 or 1 */
void view_mark_next(int step);
int view_marked_line(void);             /* or -1 */
/* Mark this one, whatever is on; -1: none */
void view_point_out(int line);
/* The sung line at this height on the screen, or -1 */
int view_line_at_height(int y);
/* Glide back to the line that is on */
void view_return(void);

/* ---- */

void view_draw(void);

#endif
