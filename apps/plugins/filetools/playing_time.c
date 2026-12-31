/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Playing Time: the core opens it from the menu of Now Playing, for the
 * current playlist. The screen is the one that Properties shows for a
 * playlist. */
#include "core_ui.h"
#include "play_time.h"
#include "screen_play_time.h"

bool app_menu_event(const struct ui_event *event)
{
    if (event->type != UI_KEY_MENU)
        return false;

    const struct ui_app_menu menu = {
        .title = ui_tr(FILES_PLAYING_TIME),
        .help = ui_tr(FILES_PLAYING_TIME_HELP),
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER /* no music beside a plugin */
        .help_part = ui_tr(FILES_PLAYING_TIME_ADDING),
#else
        .help_part = ui_tr(FILES_PLAYING_TIME_ADDING_MUSIC),
#endif
        .about = ui_tr(FILES_PLAYING_TIME_ABOUT),
    };

    ui_app_menu(&menu);
    return true;
}

static void nothing_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(FILES_PLAYING_TIME), true);
    ui_message(area, UI_ICON_NOTE, ui_tr(FILES_NO_PLAYLIST),
               ui_tr(FILES_PLAY_SOMETHING));
}

static const struct ui_screen nothing_screen = {
    .name = "nothing", .draw = nothing_draw, .event = app_menu_event,
};

static void leave(enum plugin_status status)
{
    (void)status;
    play_time_stop();
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app app = {
        .name = "playing time", .leave = leave, .texts = &filetools_texts,
    };

    (void)parameter;
    core_bars_off();
    app.first = play_time_prepare_current() ? &play_time_screen
                                            : &nothing_screen;
    enum plugin_status status = ui_run(&app);
    core_bars_back();
    return status;
}
