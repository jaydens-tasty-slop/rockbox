/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "core_ui.h"
#include "lib/simple_viewer.h"
#include "plugintexts/filetools_english.h"

static void bars(bool on)
{
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_enable(i, on, NULL);
}

static void bars_as_before(bool redraw)
{
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_undo(i, redraw);
}

void core_bars_off(void)
{
    bars(false);
}

void core_bars_back(void)
{
    bars_as_before(true);
}

static enum plugin_status leave_status = PLUGIN_OK;

void core_leave_for(enum plugin_status status)
{
    leave_status = status;
    ui_quit();
}

void open_in_plugin(const char *plugin, const char *path)
{
    core_leave_for(rb->plugin_open(plugin, path));
}

enum plugin_status core_status(enum plugin_status ran)
{
    /* Home or USB may have come first */
    return ran == PLUGIN_OK ? leave_status : ran;
}

/* ---- */

void core_show_tags(struct mp3entry *entry, struct tm *changed, int tracks)
{
    bars(true);
    if (rb->browse_id3(entry, 0, 0, changed, tracks, &view_text))
        core_leave_for(PLUGIN_USB_CONNECTED);
    bars_as_before(false);
    ui_redraw();
}

bool core_browse(const char *path, char *chosen)
{
    struct browse_context browse = {
        .dirfilter = rb->global_settings->dirfilter,
        .flags = BROWSE_SELECTONLY | BROWSE_NO_CONTEXT_MENU,
        .icon = Icon_NOICON, .root = path,
        .buf = chosen, .bufsize = MAX_PATH,
    };

    bars(true);
    rb->rockbox_browse(&browse);
    bars_as_before(false);
    ui_redraw();
    return browse.flags & BROWSE_SELECTED;
}
