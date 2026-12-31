/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef COVERS_DRAW_COVER_H
#define COVERS_DRAW_COVER_H

#include "lib/ui/ui.h"
#include "block_picture.h"

/* Draw a picture as large as r, a square. `dimmed`: so many percent of it is
 * the background. Without blocks it is a plain square. */
void draw_cover(struct rect r, const struct block *blocks, int side,
                int dimmed);

#endif
