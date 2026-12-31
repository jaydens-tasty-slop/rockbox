/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files of the view share. The screens use view.h.
 *
 * Heights in here are in sixteenths of a pixel, unless their name says
 * pixels. */
#ifndef LYRICS_VIEW_PARTS_H
#define LYRICS_VIEW_PARTS_H

#include "view.h"
#include "layout.h"
#include "options.h"

enum mode { MODE_FOLLOW, MODE_LOOK, MODE_READ };

/* Where the lyrics are: the top of this line is at this height */
struct place { int line, top; };

struct view {
    struct rect area;
    enum mode mode;
    int32_t time;                       /* ms */
    bool is_playing;

    int current, before;                /* the lines that grow and shrink */
    int held;                           /* view_hold_line(), or -1 */
    struct ui_anim emphasis;            /* of `current`; the rest of it is
                                         * left for `before` */
    struct ui_anim glide;               /* how far off its place still */

    struct place look;                  /* while looking around or reading */
    struct ui_anim fling;
    int marked;                         /* or -1 */

    /* text without times: at `from_time` it was at `from_height` */
    int32_t from_time;
    int from_height, speed;
    int total_height;

    int fade_above, fade_below;         /* pixels */
    bool was_moving;
};
extern struct view view;

/* ---- where the lyrics are: view_place.c ---- */

int view_height(void);
/* The line that a second one is sung with */
int first_of(int line);
/* How far the line is from small to large, 0..EMPHASIS_FULL */
int emphasis(int line);
int line_height(int line);
/* From the top of one line to the top of another */
int distance(int from, int to);
/* Where the line that is on belongs */
int middle(void);
int whole_pixels(int height);

/* passed / whole * scale, in 32 bits; scale is at most 1024 */
int part_of(int32_t passed, int32_t whole, int scale);
/* Too high for the view: it moves on while it is sung */
bool is_scrolling_line(int line);

/* Text without times: how far down it is at this time */
int plain_height_at(int32_t time);
struct place follow_place(void);
struct place place(void);
int top_of(int line);

/* ---- */

/* Its words take on their colour as they are sung: view.c */
bool is_filling(int line);

#endif
