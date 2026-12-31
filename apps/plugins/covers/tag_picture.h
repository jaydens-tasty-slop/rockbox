/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The picture in a song's tags, for players whose core doesn't look for
 * it: in MP3 (ID3v2), FLAC and M4A files. */
#ifndef COVERS_TAG_PICTURE_H
#define COVERS_TAG_PICTURE_H

#include "plugin.h"

/* Where a JPEG is in the file; false: there is none */
bool tag_picture_find(const char *path, int32_t *offset, int32_t *size);

#endif
