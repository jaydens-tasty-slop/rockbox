/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Properties: what there is to know about a file, a folder or a playlist.
 * The core opens it from the menu of a file, of a row in the database and of
 * the song that plays. This file chooses the screen. */
#include "properties.h"
#include "folder_count.h"
#include "hash_list.h"
#include "play_time.h"
#include "screen_play_time.h"
#include "tag_summary.h"
#include "lib/ui/ui_job.h"

bool app_menu_event(const struct ui_event *event)
{
    if (event->type != UI_KEY_MENU)
        return false;

    const struct ui_app_menu menu = {
        .title = ui_tr(LANG_PROPERTIES),
        .help = ui_tr(FILES_PROPERTIES_HELP),
        .about = ui_tr(FILES_PROPERTIES_ABOUT),
    };

    ui_app_menu(&menu);
    return true;
}

/* ---- nothing to show ---- */

static ui_text_id message;
static const char *missing;             /* the path that isn't there */

static void message_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(LANG_PROPERTIES), true);
    ui_message(area, UI_ICON_FILE, ui_tr(message),
               message == FILES_WHICH_FILE ? ui_tr(FILES_OPEN_FROM_MENU)
                                           : missing);
}

static const struct ui_screen message_screen = {
    .name = "message", .draw = message_draw, .event = app_menu_event,
};

/* ---- what was asked for ---- */

static const struct ui_screen *screen_for(const char *path)
{
    static struct dirinfo info;

    if (rb->dir_exists(path)) {
        folder_prepare(path);
        return &folder_screen;
    }
    if (kind_of_file(path_name(path)) == KIND_PLAYLIST &&
        file_info_read(path, &info)) {
        play_time_prepare_file(path, &info, tag_summary_of_playlist);
        return &play_time_screen;
    }
    if (file_prepare(path))
        return &file_screen;
    message = FILES_NOT_THERE;
    missing = path;
    return &message_screen;
}

/* Opened from the list of plugins: the song that plays */
static const struct ui_screen *screen_for_nothing(void)
{
    const struct mp3entry *track = rb->audio_current_track();

    if ((rb->audio_status() & AUDIO_STATUS_PLAY) && track && track->path[0])
        return screen_for(track->path);
    message = FILES_WHICH_FILE;
    return &message_screen;
}

/* The songs behind a row of the database, in the core's own list */
static enum plugin_status show_database_row(void)
{
#ifdef HAVE_TAGCACHE
    static struct tagcache_search search;
    static char path[MAX_PATH];

    tag_summary_clear();
    if (!rb->tagtree_entries_iterate(&search, tag_summary_add, path,
                                     sizeof(path)) || !tag_summary_show())
        ui_splash(HZ * 2, ui_tr(FILES_NO_SONG_READ));
#endif
    return core_status(PLUGIN_OK);
}

/* ---- */

static void leave(enum plugin_status status)
{
    (void)status;
    ui_job_abandon();
    folder_count_stop();
    play_time_stop();
    list_check_stop();
    hash_stop();
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app app = {
        .name = "properties", .leave = leave, .uses_plugin_buffer = true,
        .texts = &filetools_texts,
    };
    const char *path = parameter;

    if (path && rb->strcmp(path,
                           MAKE_ACT_STR(ACTIVITY_DATABASEBROWSER)) == 0) {
        ui_texts_load(app.texts);       /* no ui_run() does it here */
        return show_database_row();
    }

    core_bars_off();
    app.first = path && *path ? screen_for(path) : screen_for_nothing();
    enum plugin_status status = ui_run(&app);
    core_bars_back();
    return core_status(status);
}
