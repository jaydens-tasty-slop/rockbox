/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lyrics: the words of the song that plays, in time with it. */
#include "lyrics_app.h"
#include "loader.h"
#include "options.h"
#include "text_row.h"
#include "plugintexts/lyrics_english.h"

static bool leave_for_song;

/* ---- the song ---- */

#if FOLLOWS_MUSIC
const ui_text_id lyrics_play_label = LYRICS_PLAY;

int lyrics_first_notice(void)
{
    return 0;
}

void lyrics_follow(void)
{
    ui_replace(&follow_screen);
}

bool lyrics_song_plays(void)
{
    return song_state() != SONG_STOPPED;
}

void lyrics_play(void)
{
    song_resume_last();                 /* and read_screen sees it play */
}

static void abandon_edits(bool can_ask)
{
    timing_abandon();
    tap_abandon(can_ask);
}

static const struct ui_screen *first_screen(void)
{
    song_update();
    return lyrics_song_plays() ? &follow_screen : &read_screen;
}
#else
const ui_text_id lyrics_play_label = LYRICS_BACK_TO_SONG;

int lyrics_first_notice(void)
{
    if (options.introduced)
        return 0;
    options.introduced = true;
    return LYRICS_MUSIC_STOPS;
}

void lyrics_follow(void)
{
}

bool lyrics_song_plays(void)
{
    return false;
}

void lyrics_play(void)
{
    leave_for_song = true;
    ui_quit();
}

static void abandon_edits(bool can_ask)
{
    (void)can_ask;
}

static const struct ui_screen *first_screen(void)
{
    return &read_screen;
}
#endif

/* ---- what the screens share ---- */

int lyrics_menu(const char *const *actions, int action_count)
{
    static struct options before;
    int chosen;

    before = options;
    chosen = options_menu(actions, action_count);
    if (before.encoding != options.encoding ||
        before.read_tags != options.read_tags ||
        rb->strcmp(before.folder, options.folder))
        loader_reload();
    return chosen;
}

static void draw_not_found(struct rect area)
{
    char where[256];

    if (options.folder[0] == '/')
        rb->snprintf(where, sizeof(where), ui_tr(LYRICS_NOT_FOUND_FOLDER),
                     options.folder);
    else
        rb->strlcpy(where, ui_tr(LYRICS_NOT_FOUND), sizeof(where));
    int title_height = ui_text_wrapped_height(area.w, song.title);
    int where_height = ui_text_wrapped_height(area.w, where);
    int height = title_height + ui_metrics.text + ui_metrics.gap +
                 where_height;

    if (height < area.h)
        area = rect_centered(area, area.w, height);
    ui_text_wrapped(rect_cut_top(&area, title_height), song.title,
                    ui_colors.text, UI_CENTER);
    ui_text(rect_cut_top(&area, ui_metrics.text), song.artist,
            ui_colors.text_dim, UI_CENTER);
    rect_cut_top(&area, ui_metrics.gap);
    ui_text_wrapped(area, where, ui_colors.text_dim, UI_CENTER);
}

void lyrics_draw_missing(struct rect area)
{
    if (loader_state() == LOADING)
        ui_message(area, UI_ICON_SEARCH, ui_tr(LYRICS_LOOKING), NULL);
    else if (!song.path[0])
        ui_message(area, UI_ICON_NOTE, ui_tr(LYRICS_NO_SONG),
                   ui_tr(LYRICS_NO_SONG_DETAIL));
    else
        draw_not_found(area);
}

/* ---- */

/* The rest of the plugin's memory. Reading a file and drawing a row take
 * turns with the first piece, the lyrics have the rest. */
static bool divide_memory(void)
{
    enum { LEAST_FOR_LYRICS = 2048 };
    size_t size, shared;
    char *memory = ui_plugin_memory(&size);

    shared = ALIGN_UP(MAX(text_row_memory(), loader_work_memory()), 8);
    ALIGN_BUFFER(memory, size, 8);
    if (size < shared + LEAST_FOR_LYRICS)
        return false;
    text_row_init(memory);
    loader_init(memory + shared, size - shared, memory);
    return true;
}

/* `parameter`: a lyrics file that the user opened; from Now Playing it can be
 * the song itself */
static void start_loading(const char *parameter)
{
    size_t size;
    void *memory = loader_memory(&size);

    if (!lyrics_song_plays())
        song_find_last(memory, size);
    if (parameter && file_type_of(parameter) != FILE_TYPES)
        loader_start_file(parameter);
    else if (song.path[0])
        loader_start();
}

static void leave(enum plugin_status status)
{
    abandon_edits(status != PLUGIN_USB_CONNECTED &&
                  status != PLUGIN_POWEROFF);
    options_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app lyrics_app = {
        .name = "lyrics", .leave = leave, .uses_plugin_buffer = true,
        .texts = &lyrics_texts,
    };
    enum plugin_status status;

    options_load();
    ui_texts_load(lyrics_app.texts);
    if (!divide_memory()) {
        ui_splash(2 * HZ, ui_tr(LYRICS_NO_MEMORY));
        return PLUGIN_OK;
    }
    lyrics_app.first = first_screen();
    start_loading(parameter);
    status = ui_run(&lyrics_app);
    return leave_for_song && status == PLUGIN_OK ? PLUGIN_GOTO_WPS : status;
}
