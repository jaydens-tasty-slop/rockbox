/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The full-screen clock faces: seven looks in three modes. */
#ifndef CLOCK_FACES_H
#define CLOCK_FACES_H

#include "lib/ui/ui.h"

struct face {
    ui_text_id name;
    void (*draw)(struct rect area, const struct tm *time);
    /* A second has passed and the minute is the same: ui_redraw_rect() what
     * looks different */
    void (*redraw)(struct rect area, const struct tm *before,
                   const struct tm *now);
};

#define FACE_COUNT 7
extern const struct face faces[FACE_COUNT];

/* The one chosen in the settings, as an index in faces[] */
int face_chosen(void);
void face_choose(int index);

/* ---- for the faces: those that share a function look up which one is
 * chosen ---- */

/* The part of a face's area that the buttons in the top corners leave free */
struct rect face_below_buttons(struct rect area);
/* "Wed 16/12/2026" as the settings have it, without the day if it is too
 * wide; nothing with no date */
void face_draw_date(struct rect r, const struct tm *time);

void draw_monoline(struct rect area, const struct tm *time);
void redraw_monoline(struct rect area, const struct tm *before,
                     const struct tm *now);
void draw_stacked(struct rect area, const struct tm *time);
void redraw_stacked(struct rect area, const struct tm *before,
                    const struct tm *now);
void draw_dial(struct rect area, const struct tm *time);
void redraw_dial(struct rect area, const struct tm *before,
                 const struct tm *now);
void draw_bit_columns(struct rect area, const struct tm *time);
void redraw_bit_columns(struct rect area, const struct tm *before,
                        const struct tm *now);
void draw_bit_rows(struct rect area, const struct tm *time);
void redraw_bit_rows(struct rect area, const struct tm *before,
                     const struct tm *now);

#endif
