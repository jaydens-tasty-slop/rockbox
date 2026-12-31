/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tag_summary.h"
#include "core_ui.h"
#include "file_kind.h"
#include "playlist_file.h"
#include "song.h"
#include "lib/ui/ui_job.h"
#include "lib/mul_id3.h"
#include "lib/ui/ui.h"

static int songs_read, not_read;
static int expected;                    /* songs in the folder */
static struct playlist_file *const playlist = &shared_playlist;

/* ---- one by one ---- */

void tag_summary_clear(void)
{
    songs_read = not_read = 0;
}

bool tag_summary_add(const char *path)
{
    if (path && song_read(path)) {
        collect_id3(&song, songs_read == 0);
        songs_read++;
    } else
        not_read++;
    return true;
}

bool tag_summary_show(void)
{
    if (songs_read == 0)
        return false;
    if (not_read > 0) {
        char text[64];

        rb->snprintf(text, sizeof(text), ui_tr(FILES_NOT_READ), not_read);
        ui_splash(HZ, text);
    }
    if (songs_read + not_read > 1)      /* `song` isn't the only one's */
        finalize_id3(&song);
    core_show_tags(&song, NULL, songs_read);
    return true;
}

/* ---- the screen ---- */

static bool folder_step(void)
{
    enum walk_found found = walk_next(&shared_walk);

    if (found == WALK_FILE && kind_of_file(shared_walk.name) == KIND_MUSIC)
        tag_summary_add(shared_walk.path_fits ? shared_walk.path : NULL);
    return found != WALK_DONE;
}

static bool playlist_step(void)
{
    enum playlist_found found = playlist_file_next(playlist);

    if (found == PLAYLIST_SONG)
        tag_summary_add(playlist->path);
    return found != PLAYLIST_DONE;
}

static void set_count(struct ui_job_status *status)
{
    status->count = songs_read + not_read;
    status->unit = ui_plural(FILES_UNIT_SONGS, status->count);
}

static void folder_status(struct ui_job_status *status)
{
    set_count(status);
    status->place = path_name(shared_walk.path);
    if (expected > 0)
        status->permille = MIN((songs_read + not_read) * 1000 / expected, 1000);
}

static void playlist_status(struct ui_job_status *status)
{
    set_count(status);
    if (playlist->size > 0)
        status->permille = (int64_t)playlist->position * 1000 / playlist->size;
}

static void finish(bool complete)
{
    if (complete && !tag_summary_show())
        ui_toast(ui_tr(FILES_NO_SONG_READ));
}

static void folder_finish(bool complete)
{
    walk_stop(&shared_walk);
    finish(complete);
}

static void playlist_finish(bool complete)
{
    playlist_file_close(playlist);
    finish(complete);
}

void tag_summary_of_folder(const char *path, int songs)
{
    static struct ui_job job = {
        .step = folder_step,
        .status = folder_status, .finish = folder_finish,
    };

    tag_summary_clear();
    expected = songs;
    job.title = ui_tr(FILES_READING_SONGS);
    if (walk_start(&shared_walk, path))
        ui_job_run(&job);
}

void tag_summary_of_playlist(const char *path)
{
    static struct ui_job job = {
        .step = playlist_step,
        .status = playlist_status, .finish = playlist_finish,
    };

    tag_summary_clear();
    job.title = ui_tr(FILES_READING_SONGS);
    if (playlist_file_open(playlist, path))
        ui_job_run(&job);
}
