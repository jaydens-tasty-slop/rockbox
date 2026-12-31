/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where an album's picture is: in one of its songs' files or in a file beside
 * it, looked for as Rockbox does for Now Playing. For the picture maker's
 * thread only. */
#ifndef COVERS_PICTURE_SOURCE_H
#define COVERS_PICTURE_SOURCE_H

#include "album_list.h"

enum picture_kind { PICTURE_NONE, PICTURE_JPEG, PICTURE_BMP };

struct picture_source {
    enum picture_kind kind;
    char path[MAX_PATH];
    int32_t offset, size;       /* within the file; size 0: all of it */
    int flags;                  /* of clip_jpeg_fd() */
    uint32_t stamp;             /* another value once the picture changed */
};

/* `work`: a struct mp3entry, for the song's tags. false: the album's songs
 * can't be looked at now. With no picture it is true and the kind
 * PICTURE_NONE. */
bool picture_source_find(const struct album *album,
                         struct picture_source *source, void *work);

/* The path of the album's first or last song, or NULL. Kept until the next
 * call of either. */
const char *picture_source_song(const struct album *album, bool last);

#endif
