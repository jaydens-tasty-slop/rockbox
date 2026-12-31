/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where things stand on the shelf's screen, between header and buttons. */
#ifndef COVERS_SHELF_LAYOUT_H
#define COVERS_SHELF_LAYOUT_H

#include "lib/ui/ui_rect.h"

struct shelf_layout {
    struct rect stage;          /* as wide as `area` */
    struct rect texts;          /* the title, and the details under it */
    struct rect bar;            /* empty: it has no room */
    int side;                   /* the front album's picture */
    int lines;                  /* of the texts */
};

/* `side` and `bar_height` as they should be, a line of text as high as `text`.
 * In a low area first the bar goes, then the picture gets smaller, and before
 * it is too small the details go. */
struct shelf_layout shelf_lay_out(struct rect area, int side, int text,
                                  int bar_height);

#endif
