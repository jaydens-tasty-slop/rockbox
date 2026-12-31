/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Playing the songs of the open album (songs.h), and what plays now. */
#ifndef COVERS_PLAY_H
#define COVERS_PLAY_H

#include "album_list.h"

enum play_result {
    PLAY_KEPT_PLAYLIST,         /* the user's answer */
    PLAY_FAILED,
    PLAY_STARTED,
    PLAY_ON_LEAVING,            /* it starts in Now Playing: go there */
};

/* A new playlist of the album, played from this row on */
enum play_result play_album_from(int row);
enum play_result play_album_shuffled(void);
/* To the present playlist, after the song now playing or at its end. Returns
 * how many songs were added. */
int add_album(bool next);

/* Is the song that is heard now from this album? */
bool is_playing(const struct album *album);

/* The song now playing, or the one that would go on; NULL: none */
const char *playing_path(void);
/* A song's album in the list, or -1, also for NULL. `memory` is for the song's
 * tags: a struct mp3entry. */
int album_of(const char *path, void *memory);

#endif
