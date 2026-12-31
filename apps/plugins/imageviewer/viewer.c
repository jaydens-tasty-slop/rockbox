/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Shows pictures: bmp, jpeg, png, gif and ppm. Without a file, the cover of
 * the song that plays. Another plugin can have one picture shown: after its
 * path come a tab and the plugin's own, which is then started with "-resume". */
#include "picture.h"
#include "viewer_screens.h"
#include "viewer_settings.h"
#include "plugintexts/imageviewer_english.h"

static void leave(enum plugin_status status)
{
    (void)status;
    picture_close();
    viewer_settings_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app viewer = {
        .name = "imageviewer", .first = &picture_screen, .leave = leave,
        .uses_plugin_buffer = true, .texts = &imageviewer_texts };

    ui_texts_load(viewer.texts);
    viewer_settings_load();
    char path[MAX_PATH];
    char *caller = NULL;

    if (parameter)
    {
        rb->strlcpy(path, parameter, sizeof(path));
        caller = rb->strchr(path, '\t');
        if (caller)
            *caller++ = '\0';
        picture_screen_open(path, caller);
    }
    else if (!picture_screen_open_cover())
    {
        ui_splash(HZ * 2, ui_tr(IMAGEVIEWER_NO_COVER));
        return PLUGIN_OK;
    }
    enum plugin_status status = ui_run(&viewer);
    return status == PLUGIN_OK && caller ? rb->plugin_open(caller, "-resume") : status;
}
