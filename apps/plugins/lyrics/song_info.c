/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "song.h"
#include "lib/ui/ui_path.h"

struct song song;

void song_describe(const char *path, const struct mp3entry *entry)
{
    rb->strlcpy(song.path, path, sizeof(song.path));
    song.artist[0] = '\0';
    song.length = entry ? entry->length : 0;
    if (entry && entry->artist)
        rb->strlcpy(song.artist, entry->artist, sizeof(song.artist));
    if (entry && entry->title && entry->title[0])
        rb->strlcpy(song.title, entry->title, sizeof(song.title));
    else
        path_title(song.title, sizeof(song.title), song.path);
}

static bool describe_file(const char *path, struct mp3entry *entry)
{
    int file = rb->open(path, O_RDONLY);
    bool is_known;

    if (file < 0)
        return false;
    is_known = rb->get_metadata(entry, file, path);
    rb->close(file);
    song_describe(path, is_known ? entry : NULL);
    return true;
}

bool song_can_resume(void)
{
    return rb->global_status->resume_index >= 0 &&
           (rb->playlist_amount() > 0 || rb->playlist_resume() >= 0);
}

bool song_find_last(void *memory, size_t size)
{
    struct {
        struct playlist_track_info track;
        struct mp3entry entry;
    } *work = memory;

    if (size < sizeof(*work) || !song_can_resume())
        return false;
    if (rb->playlist_get_track_info(NULL, rb->global_status->resume_index,
                                    &work->track) < 0)
        return false;
    return describe_file(work->track.filename, &work->entry);
}
