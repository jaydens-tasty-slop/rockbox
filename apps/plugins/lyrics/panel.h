/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A screen that works on the lyrics while the song plays: the header, the
 * lyrics, and a panel below with a line of text and room for buttons. With
 * keys only, arrows beside the text say that Up and Down work it. */
#ifndef LYRICS_PANEL_H
#define LYRICS_PANEL_H

#include "lib/ui/ui.h"

/* The lyrics' part of the screen. `button_rows`: how many the panel has with
 * touch; with keys it has none, but the hint. */
struct rect panel_lyrics_area(int button_rows);
/* Draw all but the buttons, and return their rows' room */
struct rect panel_draw(int button_rows, const char *title, const char *text,
                       const char *select_hint, const char *right_hint);

#endif
