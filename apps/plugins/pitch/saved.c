/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"
#include "lib/ui/ui_saved.h"

#define SAVED_FILE    PLUGIN_DATA_DIR "/pitch_screen.dat"
#define SAVED_VERSION 0x50495401        /* "PIT", 1 */

struct saved saved;
static struct ui_saved file = {
    .path = SAVED_FILE, .parts = { { &saved, sizeof(saved) } },
};

void saved_load(void)
{
    if (ui_saved_load_settings(&file) &&
        saved.version == SAVED_VERSION && saved.fine_steps <= 1)
        return;
    saved = (struct saved){ .version = SAVED_VERSION };
    ui_saved_is_unchanged(&file);
}

void saved_save(void)
{
    ui_saved_store_settings(&file);
}
