/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "open_file.h"
#include "core_ui.h"
#include "paths.h"
#include "lib/ui/ui.h"

const char *open_file_verb(enum file_kind kind)
{
    return ui_tr(kind == KIND_MUSIC || kind == KIND_PLAYLIST ? LANG_PLAY
                                                             : UI_OPEN);
}

/* ---- playing ---- */

/* Play the current playlist from this song on, and leave for Now Playing */
static void start_playlist(int index)
{
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
    /* The decoder goes where this app is: leave word where to start */
    static struct playlist_track_info info;
    struct system_status *status = rb->global_status;

    if (rb->playlist_get_track_info(NULL, index, &info) < 0)
        return;
    status->resume_index = index;
    status->resume_crc32 = rb->crc_32(info.filename,
                                      rb->strlen(info.filename), 0xffffffff);
    status->resume_elapsed = 0;
    status->resume_offset = 0;
#else
    rb->playlist_start(index, 0, 0);
#endif
    core_leave_for(PLUGIN_GOTO_WPS);
}

static int index_in_playlist(const char *path)
{
    static struct playlist_track_info info;
    int amount = rb->playlist_amount();

    for (int i = 0; i < amount; i++) {
        if (rb->playlist_get_track_info(NULL, i, &info) == 0 &&
            rb->strcmp(info.filename, path) == 0)
            return i;
        rb->yield();
    }
    return -1;
}

static bool play_song(const char *path)
{
    char folder[MAX_PATH];

    path_folder(folder, path);
    if (!rb->warn_on_pl_erase() || rb->playlist_create(folder, NULL) < 0)
        return false;
    rb->splash(0, ui_tr_id(LANG_WAIT));
    rb->playlist_insert_directory(NULL, folder, PLAYLIST_INSERT_LAST, false,
                                  false, NULL);
    int index = index_in_playlist(path);
    if (index < 0)
        return false;
    if (rb->global_settings->playlist_shuffle)
        index = rb->playlist_shuffle(*rb->current_tick, index);
    start_playlist(index);
    return true;
}

static bool play_playlist(const char *path)
{
    char folder[MAX_PATH];

    path_folder(folder, path);
    if (!rb->warn_on_pl_erase() ||
        rb->playlist_create(folder, path_name(path)) < 0 ||
        rb->playlist_amount() == 0)
        return false;
    int index = rb->global_settings->playlist_shuffle
                ? rb->playlist_shuffle(*rb->current_tick, -1) : 0;
    start_playlist(index);
    return true;
}

/* ---- opening ---- */

static bool open_in_viewer(const char *path)
{
    char plugin[MAX_PATH];
    int attribute = rb->filetype_get_attr(path);

    if (!rb->filetype_get_plugin(attribute, plugin, sizeof(plugin))) {
        ui_toast(ui_tr(FILES_NO_APP));
        return false;
    }
    open_in_plugin(plugin, path);
    return true;
}

bool open_file(const char *path)
{
    enum file_kind kind = kind_of_file(path_name(path));
    bool opened;

    if (!rb->file_exists(path)) {
        ui_toast(ui_tr(FILES_GONE));
        return false;
    }
    if (kind != KIND_MUSIC && kind != KIND_PLAYLIST)
        return open_in_viewer(path);
    opened = kind == KIND_MUSIC ? play_song(path) : play_playlist(path);
    if (!opened)
        ui_toast(ui_tr(FILES_NOT_PLAYED));
    ui_redraw();                        /* the core may have drawn */
    return opened;
}
