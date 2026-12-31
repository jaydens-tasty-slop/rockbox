/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Files that are cut short or have wrong bytes: they play as far as they go,
 * or the user is told why not. The sanitizers watch the rest. */
#ifndef TEST_DAMAGE_H
#define TEST_DAMAGE_H

#include "../../testing/check.h"
#include "app.h"
#include "songs.h"

/* Open it, play some of it, and jump about in it */
static void use_damaged_song(const uint8_t *bytes, int size)
{
    /* a copy that ends where the file does */
    uint8_t *file = malloc(size ? size : 1);
    struct song song;
    char text[1000];

    memcpy(file, bytes, size);
    ui_text_id problem = app_open_song(file, size, &song);
    if (problem)
        CHECK(ui_tr(problem)[0]);
    else {
        app_play(300);
        format->seek(song.length / 2);
        app_play(300);
        format->seek(song.length + 1000);
        app_play(100);
        for (int i = 0; i < format->page_count; i++)
            format->pages[i].write(text, sizeof(text));
        CHECK(song.length >= 0 && song.channels <= MAX_CHANNELS);
    }
    format->close();
    CHECK_NUMBER(app_open_files(), 0);
    free(file);
}

/* Cut after each of its first bytes, and at some places after them */
static inline void check_cut_song(const struct song_file *song)
{
    for (int size = 0; size < song->size; size += size < 300 ? 1 : 97)
        use_damaged_song(song->bytes, size);
}

/* The same wrong bytes in every run */
static inline void check_wrong_bytes(const struct song_file *song, int times)
{
    static struct song_file damaged;

    srand(1);
    for (; times > 0; times--) {
        damaged = *song;
        for (int wrong = rand() % 6; wrong >= 0; wrong--)
            damaged.bytes[rand() % song->size] = rand();
        use_damaged_song(damaged.bytes, damaged.size);
    }
}

#endif
