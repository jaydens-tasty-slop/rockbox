/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The bead: a glowing dot that marks "now" in every tool. It runs along a
 * track or around a dial. */
#ifndef CLOCK_BEAD_H
#define CLOCK_BEAD_H

#include "lib/ui/ui.h"

/* A place between pixels, in UI_SUBPIXELS() */
struct point { int x, y; };

#define BEAD_RADIUS (UI_SMALL ? UI_SUBPIXELS(5) / 2 : UI_SUBPIXELS(5))
/* The room a track takes across; the glow is a little larger */
#define TRACK_SIZE  (UI_SMALL ? 9 : 20)

void bead_draw(struct point center, ui_color color);
/* The rectangle around both points and `reach` pixels more on each side */
void redraw_around(struct point one, struct point other, int reach);
/* its glow reaches three times the radius, which is in UI_SUBPIXELS() */
void bead_draw_sized(struct point center, int radius, ui_color color);
/* The bead has moved: draw where it was and where it is again */
void bead_redraw(struct point before, struct point after);

/* A track runs along the longer side of its rectangle, down the middle */
struct point track_point(struct rect track, int permille);
/* The line, from one place on it to another */
void track_line(struct rect track, int from_permille, int to_permille,
                ui_color color, int opacity);
/* A line with a bead on it, the part behind the bead tinted */
void bead_track(struct rect track, int permille);
void bead_track_redraw(struct rect track, int before, int after);

/* Where the bead is at this second of a minute */
int second_permille(const struct tm *time);

#endif
