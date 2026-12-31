/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "song.h"

struct mp3entry song;

bool song_read(const char *path)
{
    return rb->get_metadata(&song, -1, path);
}
