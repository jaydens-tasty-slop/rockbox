/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "viewer_settings.h"
#include "lib/configfile.h"

/* The file of the older viewer, whose settings still count. */
#define SETTINGS_FILE     "imageviewer.cfg"
#define OLDEST_VERSION    1
#define SETTINGS_VERSION  3
#define LONGEST_SLIDE     60

struct viewer_settings viewer_settings = { .slideshow_seconds = 5, .captions = true };
static struct viewer_settings saved;

static const struct configdata entries[] = {
    { TYPE_INT, 1, LONGEST_SLIDE, { .int_p = &viewer_settings.slideshow_seconds },
      "Slideshow Time", NULL },
    { TYPE_BOOL, 0, 1, { .bool_p = &viewer_settings.captions }, "Captions", NULL },
    { TYPE_BOOL, 0, 1, { .bool_p = &viewer_settings.knows_controls }, "Knows Controls", NULL },
};

void viewer_settings_load(void)
{
    configfile_load(SETTINGS_FILE, entries, ARRAYLEN(entries), OLDEST_VERSION);
    saved = viewer_settings;
}

void viewer_settings_save(void)
{
    if (!rb->memcmp(&saved, &viewer_settings, sizeof(saved)))
        return;
    configfile_save(SETTINGS_FILE, entries, ARRAYLEN(entries), SETTINGS_VERSION);
    saved = viewer_settings;
}
