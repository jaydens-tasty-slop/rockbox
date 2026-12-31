/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What stands in a picture's file before the picture: when it was taken, and
 * a small one of it for lists. */
#ifndef CAMERA_EXIF_H
#define CAMERA_EXIF_H

#include "plugin.h"

#define EXIF_MOST_BYTES     256
#define EXIF_MOST_THUMBNAIL 60000       /* its place is 64 KB with the rest */

/* Makes the start of a JPEG file, its first two bytes included, and returns
 * how long it is. If `thumbnail_size` isn't 0, the thumbnail follows right
 * behind it, and then the rest of the picture's own file. `taken` is NULL if
 * the clock isn't set. */
int exif_make(uint8_t bytes[EXIF_MOST_BYTES], const struct tm *taken,
              size_t thumbnail_size);

/* Finds the thumbnail in an open file of ours. false: it has none. */
bool exif_find_thumbnail(int file, uint32_t *place, uint32_t *size);

#endif
