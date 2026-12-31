/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sim_ear.h"

#define FILE_NAME   PLUGIN_DATA_DIR "/say_again_mic.wav"
#define HEADER_SIZE 44
#define MUSIC_FILE  PLUGIN_DATA_DIR "/say_again_music.mp3"

/* The file is opened each time: the plugin never knows when the last read
 * is, and leaves no file open */
void sim_ear_read(int16_t *samples, int count)
{
    static int position = HEADER_SIZE;
    int size = count * sizeof(*samples), got = 0;
    int file = rb->open(FILE_NAME, O_RDONLY);

    if (file >= 0) {
        rb->lseek(file, position, SEEK_SET);
        got = MAX(rb->read(file, samples, size), 0);
        rb->close(file);
    }
    memset((char *)samples + got, 0, size - got);
    position += got;
}

void sim_play_music(void)
{
    if (rb->audio_status() || !rb->file_exists(MUSIC_FILE))
        return;
    rb->playlist_create("/", NULL);
    rb->playlist_insert_track(NULL, MUSIC_FILE, PLAYLIST_INSERT_LAST, false,
                              false);
    rb->playlist_start(0, 0, 0);
}
