/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The plugin camera.rock: it only starts the app, which is an overlay
 * (../arena.h). As little as possible of it is in the way of the camera. */
#include "plugin.h"
#include "lib/overlay.h"

/* The app needs the memory that music plays from */
static bool may_stop_music(void)
{
    static const char *lines[] = {
        "The camera needs the memory that music plays from.",
        "Stop the music?",
    };
    static const struct text_message message = { lines, ARRAYLEN(lines) };

    return !rb->audio_status() ||
           rb->gui_syncyesno_run(&message, NULL, NULL) == YESNO_YES;
}

enum plugin_status plugin_start(const void *parameter)
{
    enum plugin_status status;

    if (!may_stop_music())
        return PLUGIN_OK;
    status = run_overlay(parameter, PLUGIN_APPS_DIR "/camera.ovl", "Camera");
    if (status == PLUGIN_USB_CONNECTED) {
        /* USB needs the memory that the app was in */
        rb->plugin_release_audio_buffer();
        rb->default_event_handler(SYS_USB_CONNECTED);
    }
    return status;
}
