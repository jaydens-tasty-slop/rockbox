/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "save.h"
#include "loader.h"
#include "retime.h"
#include "lib/ui/ui.h"
#include "lib/ui/ui_files.h"
#include "plugintexts/lyrics.h"

/* A file with stamps gets new ones in place. Of all others, a new file is
 * written. */
static bool has_stamps(void)
{
    return !lyrics_source.is_tag && lyrics_source.format != FORMAT_PLAIN;
}

/* .lrc in place of the ending, if they weren't in such a file already */
static bool target_path(char *path, int size)
{
    bool keeps_name = !lyrics_source.is_tag && lyrics_source.type != FILE_TXT;
    char *dot, *slash;

    rb->strlcpy(path, lyrics_source.path, size);
    if (keeps_name)
        return true;
    dot = rb->strrchr(path, '.');
    slash = rb->strrchr(path, '/');
    if (dot && dot > slash)
        *dot = '\0';
    return rb->strlcat(path, file_endings[FILE_LRC], size) < (size_t)size;
}

bool save_replaces_another(void)
{
    char path[MAX_PATH];

    return target_path(path, sizeof(path)) &&
           rb->strcmp(path, lyrics_source.path) && !ui_file_is_missing(path);
}

/* ---- writing ---- */

static bool write_file(void *context, const void *bytes, int size)
{
    (void)context;
    return ui_file_write(bytes, size);
}

static bool write_with_new_stamps(int later, const struct text_output *output)
{
    int old = rb->open(lyrics_source.path, O_RDONLY);
    bool is_complete;

    if (old < 0)
        return false;
    is_complete = retime_file(&lyrics, later, loader_open_text(old),
                              lyrics_source.format, output);
    rb->close(old);
    return is_complete;
}

static bool write_anew(int later, const struct text_output *output)
{
    /* never a file with less in it than there was */
    return !lyrics.is_full && !lyrics.skips_words &&
           write_lrc_file(&lyrics, later, lyrics_source.title,
                          lyrics_source.artist, output);
}

static bool write_new_file(const char *path, int later)
{
    static const struct text_output output = { write_file, NULL };
    bool is_complete;

    if (!ui_file_recover(path) || !ui_file_begin(path))
        return false;
    if (has_stamps())
        is_complete = write_with_new_stamps(later, &output);
    else
        is_complete = write_anew(later, &output);
    return ui_file_finish(is_complete) == UI_FILE_SAVED;
}

bool save_lyrics(int later)
{
    char path[MAX_PATH];

    if (!target_path(path, sizeof(path)) || !write_new_file(path, later)) {
        ui_log("not saved: %s", path);
        return false;
    }
    ui_log("saved %s", path);
    rb->reload_directory();
    loader_start_file(path);
    return true;
}

void save_lyrics_asking(int later)
{
    if (save_replaces_another() &&
        !ui_confirm(ui_tr(LYRICS_REPLACE))) {
        loader_reload();                /* the times as they still are */
        return;
    }
    if (save_lyrics(later)) {
        ui_toast(ui_tr(LYRICS_SAVED));
        return;
    }
    loader_reload();
    ui_toast(ui_tr(LYRICS_NOT_SAVED));
}
