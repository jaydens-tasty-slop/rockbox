/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"
#include "lib/ui/ui_saved.h"

#define SAVED_FILE    PLUGIN_APPS_DATA_DIR "/camera.dat"
#define SAVED_MAGIC   0x43414d52
#define SAVED_VERSION 1

struct saved saved;
static struct ui_saved file = {
    .path = SAVED_FILE, .parts = { { &saved, sizeof(saved) } },
};

static bool is_usable(void)
{
    return saved.magic == SAVED_MAGIC && saved.version == SAVED_VERSION &&
           saved.use < CAMERA_USES && saved.timer_seconds <= 30 &&
           saved.quality[CAMERA_STILLS] < QUALITIES &&
           saved.quality[CAMERA_VIDEO] < QUALITIES;
}

void saved_load(void)
{
    if (ui_saved_load_settings(&file) && is_usable())
        return;
    memset(&saved, 0, sizeof(saved));
    saved.magic = SAVED_MAGIC;
    saved.version = SAVED_VERSION;
    saved.sound = 1;
    saved.quality[CAMERA_STILLS] = QUALITY_NORMAL;
    saved.quality[CAMERA_VIDEO] = QUALITY_NORMAL;
}

void saved_save(void)
{
    ui_saved_store_settings(&file);
}
