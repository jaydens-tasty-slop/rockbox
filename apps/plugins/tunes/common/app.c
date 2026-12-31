/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The app of both plugins: which song is on, and what comes after it. */
#include "app.h"
#include "folder.h"
#include "options.h"
#include "player.h"
#include "strip.h"

#define POLL_HZ         10
#define RESTART_AFTER   3000    /* ms; before it, Previous goes to a file */

static const struct format *format;
static ui_text_id problem;
static bool is_opening;
static bool is_first_open;      /* the song still has to be opened */

const struct format *app_format(void)
{
    return format;
}

ui_text_id app_problem(void)
{
    return problem;
}

bool app_is_opening(void)
{
    return is_opening;
}

/* ---- songs ---- */

void app_apply_repeat(void)
{
    if (player_has_song())
        player_set_loop(options.repeat == REPEATS_SONG);
}

void app_apply_shuffle(void)
{
    folder_shuffle(options.shuffle);
}

/* false: it can't be played */
static bool open_present(void)
{
    const char *path = folder_path();

    player_close();
    is_opening = true;
    ui_redraw();
    ui_draw_now();
    problem = player_open(path);
    is_opening = false;
    strip_to_start();
    play_show_present();
    if (problem)
        return false;
    rb->strlcpy(options.last_path, path, sizeof(options.last_path));
    app_apply_repeat();
    player_play(true);
    return true;
}

/* What a key asked for; the next song that comes by itself says nothing */
static void open_and_say(void)
{
    bool is_open = open_present();

    ui_say(is_open ? player_song()->title : ui_tr(problem));
}

void app_open(int file)
{
    folder_choose(file);
    open_and_say();
}

void app_step(int by)
{
    if (by < 0 && player_has_song() && player_moment().time > RESTART_AFTER) {
        player_seek(0);
        play_show_present();
        return;
    }
    if (!folder_count())
        return;
    folder_step(by);
    open_and_say();
}

void app_reopen(void)
{
    long time = player_moment().time;
    bool was_playing = player_is_playing();

    if (!player_has_song() || !open_present())
        return;
    player_play(was_playing);
    player_seek(time);
    play_show_present();
}

/* The next that can be played, so that a damaged file doesn't end the
 * music */
static void continue_with_next(void)
{
    for (int tries = folder_count(); tries > 0; tries--) {
        bool went_on = folder_step(1);

        if (!went_on && options.repeat != REPEATS_FOLDER) {
            folder_step(-1);
            break;
        }
        if (open_present())
            return;
    }
    if (!player_has_song())
        return;
    player_play(false);
    player_seek(0);
    play_show_present();
}

static void show_volume(void)
{
    static int shown;
    int volume = rb->global_status->volume;
    char text[48];

    if (shown && volume != shown) {
        rb->snprintf(text, sizeof(text), ui_tr(TUNES_VOLUME),
                     rb->sound_val2phys(SOUND_VOLUME, volume),
                     rb->sound_unit(SOUND_VOLUME));
        ui_toast(text);
    }
    shown = volume;
}

static void poll(void)
{
    if (is_first_open) {
        is_first_open = false;
        open_and_say();
    }
    if (player_is_playing())
        rb->reset_poweroff_timer();
    if (player_has_ended())
        continue_with_next();
    else if (format->wants_reopening && format->wants_reopening())
        app_reopen();
    show_volume();
}

/* ---- the menu ---- */

static void open_menu_entry(int entry)
{
    static const struct ui_screen *const screens[] = {
        &files_screen, &channels_screen, &pages_screen, &settings_screen,
    };

    if (entry >= 0 && entry < (int)ARRAYLEN(screens))
        ui_push(screens[entry]);
}

void app_menu(void)
{
    static const ui_text_id names[] = {
        TUNES_SONGS, LANG_CHANNELS, TUNES_ABOUT_SONG, LANG_SETTINGS,
    };
    static int selected;
    const char *entries[ARRAYLEN(names)];
    const struct ui_app_menu menu = {
        .title = ui_tr(format->title), .entries = entries,
        .count = ARRAYLEN(entries), .selected = &selected,
        .about = ui_tr(format->about), .no_playback = true,
        .help = ui_tr(TUNES_HELP),
#ifdef HAVE_TOUCH_GESTURES
        .help_part = ui_tr(TUNES_HELP_SWIPE),
#else
        .help_part = "",
#endif
    };

    ui_tr_all(entries, names, ARRAYLEN(names));
    open_menu_entry(ui_app_menu(&menu));
}

/* ---- the start and the end ---- */

static void leave(enum plugin_status status)
{
    (void)status;
    player_stop();
    options_save();
}

static bool may_stop_music(void)
{
    if (!rb->audio_status())
        return true;
    ui_say_now(ui_tr(TUNES_STOP_MUSIC));
    return rb->yesno_pop_confirm(ui_tr(TUNES_STOP_MUSIC));
}

enum plugin_status tunes_run(const struct format *the_format,
                             const struct ui_text_table *texts,
                             const char *path)
{
    static struct ui_app app = {
        .first = &play_screen, .poll = poll, .poll_hz = POLL_HZ,
        .leave = leave, .uses_plugin_buffer = true,
    };
    enum plugin_status status;

    ui_texts_load(texts);               /* there may be a question first */
    if (!may_stop_music())
        return PLUGIN_OK;
    format = the_format;
    app.name = format->name;
    app.texts = texts;
    options_load(format);
    if (!path && options.last_path[0] && rb->file_exists(options.last_path))
        path = options.last_path;
    if (!player_start(format)) {
        ui_splash(2 * HZ, ui_tr(TUNES_NO_MEMORY));
        return PLUGIN_ERROR;
    }
    format->apply_options(options.values);
    is_first_open = is_opening = path != NULL;
    if (path) {
        folder_read(path, format->extensions);
        app_apply_shuffle();
    } else
        problem = TUNES_NO_SONG_YET;
    status = ui_run(&app);
    player_stop();
    return status;
}
