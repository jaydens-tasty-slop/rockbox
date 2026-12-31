/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For the simulators only: there is nobody there to start a song. The files
 * are on the card, in visualizer-test/. */
#include "source.h"
#include "samples.h"

#define TEST_DIR "/visualizer-test"

#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER

/* This player's music stops when a plugin starts, and so Visualizer is not
 * built for it. Its simulator has it to show the small screen: a recording
 * stands in for the music. */

/* 16-bit stereo at source_rate(), without a header; it starts over at its
 * end */
#define SOUND_FILE TEST_DIR "/music.raw"

static int sound = -1;

void source_open(void)
{
    if (sound < 0)
        sound = rb->open(SOUND_FILE, O_RDONLY);
}

void source_close(void)
{
    if (sound >= 0)
        rb->close(sound);
    sound = -1;
}

enum source_state source_update(int elapsed)
{
    static struct frame frames[SAMPLE_FRAMES];
    int wanted = MIN(source_rate() * elapsed / HZ, (unsigned)SAMPLE_FRAMES);
    int count;

    if (sound < 0)
        return SOURCE_NOTHING;
    count = rb->read(sound, frames, wanted * sizeof(frames[0]));
    if (count <= 0) {
        rb->lseek(sound, 0, SEEK_SET);
        count = 0;
    }
    samples_append(frames, count / sizeof(frames[0]));
    return SOURCE_PLAYING;
}

unsigned source_rate(void)
{
    return SAMPR_44;
}

const char *source_title(void)
{
    return "Recording";
}

const char *source_detail(void)
{
    return "In place of music";
}

#else

/* One path on a line: the songs to play */
#define PLAYLIST_FILE TEST_DIR "/play.txt"

void sim_play_test_music(void)
{
    char path[MAX_PATH];
    int list;

    if (rb->audio_status() ||
        (list = rb->open(PLAYLIST_FILE, O_RDONLY)) < 0)
        return;
    rb->playlist_create("/", NULL);
    while (rb->read_line(list, path, sizeof(path)) > 0)
        rb->playlist_insert_track(NULL, path, PLAYLIST_INSERT_LAST, false,
                                  false);
    rb->close(list);
    rb->playlist_start(0, 0, 0);
}

#endif
