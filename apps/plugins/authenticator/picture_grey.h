/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICTURE_GREY_H
#define PICTURE_GREY_H
/* A picture on the card in shades of grey, one byte a pixel */

#include "plugin.h"

enum picture_kind {
    PICTURE_UNREADABLE,         /* the card, or a file that isn't whole */
    PICTURE_UNKNOWN,            /* no JPEG or BMP */
    PICTURE_PNG,
    PICTURE_JPEG,
    PICTURE_COARSE_JPEG,        /* progressive: Rockbox reads it at an eighth
                                 * of its size */
    PICTURE_BMP,
};

struct picture {
    enum picture_kind kind;
    int width, height;          /* in the file, then of the grey one */
};

/* What the file is, by its first bytes, and how large */
void picture_look_at(const char *path, struct picture *picture);

/* Makes it at most `most` pixels, in *grey, and no larger than it is. The
 * decoder needs `work` for itself. go_on() is asked for each row.
 * false: it can't be read, or go_on() said no. */
bool picture_read_grey(const char *path, struct picture *picture,
                       uint8_t *grey, int most, int most_side,
                       void *work, size_t work_size, bool (*go_on)(void));

#endif
