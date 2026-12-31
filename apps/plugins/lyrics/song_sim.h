/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For the simulators only: nobody is there to start a song. */
#ifndef LYRICS_SONG_SIM_H
#define LYRICS_SONG_SIM_H

/* A song's path on each line */
#define TEST_PLAYLIST "/lyrics-test/play.txt"

#if defined(SIMULATOR) && !defined(HAVE_SHARED_CODEC_PLUGIN_BUFFER)
/* Start them, once */
static inline void sim_play_test_songs(void)
{
    static bool was_done;
    char path[MAX_PATH];
    int list;

    if (was_done || rb->audio_status())
        return;
    was_done = true;
    list = rb->open(TEST_PLAYLIST, O_RDONLY);
    if (list < 0)
        return;
    rb->playlist_create("/", NULL);
    while (rb->read_line(list, path, sizeof(path)) > 0)
        rb->playlist_insert_track(NULL, path, PLAYLIST_INSERT_LAST, false,
                                  false);
    rb->close(list);
    rb->playlist_start(0, 0, 0);
}
#else
static inline void sim_play_test_songs(void) { }
#endif

#endif
