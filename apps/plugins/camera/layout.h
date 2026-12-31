/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where things are around the picture. The picture's own place belongs to
 * the camera's driver while it shows what it sees, so nothing is over it. */
#ifndef CAMERA_LAYOUT_H
#define CAMERA_LAYOUT_H

#include "lib/ui/ui.h"

struct layout {
    struct rect header;
    struct rect picture;                /* as wide as the screen */
    struct rect modes;                  /* Photo and Video */
    struct rect gallery, shutter, extra;
};

/* For a picture of this shape */
struct layout lay_out(int width, int height);

#endif
