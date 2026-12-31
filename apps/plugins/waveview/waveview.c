/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Wave Viewer: a .wav file as a picture, from the whole of it down to single
 * samples. It only ever reads the file. */
#include "app.h"
#include "recording.h"
#include "saved.h"
#include "plugintexts/waveview_english.h"

static bool leaves_to_play;

int app_menu(const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = ui_tr(WAVEVIEW_NAME), .entries = entries, .count = count,
        .help = ui_tr(WAVEVIEW_HELP), .help_part = ui_tr(WAVEVIEW_KEYS_HELP),
        .about = ui_tr(WAVEVIEW_ABOUT),
    };

    return ui_app_menu(&menu);
}

void app_leave_to_play(void)
{
    leaves_to_play = true;
    ui_quit();
}

static void leave(enum plugin_status status)
{
    (void)status;
    recording_close();
    saved_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app wave_app = {
        .name = "waveview", .first = &wave_screen, .leave = leave,
        .texts = &waveview_texts,
    };

    saved_load();
    if (parameter)
        recording_open(parameter);
    enum plugin_status status = ui_run(&wave_app);
    return leaves_to_play && status == PLUGIN_OK ? PLUGIN_GOTO_WPS : status;
}
