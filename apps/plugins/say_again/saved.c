/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"
#include "phrase.h"
#include "lib/ui/ui_saved.h"

#define FILE_NAME       PLUGIN_DATA_DIR "/say_again.dat"
#define SAVED_VERSION   0x4f424201      /* "OBB", 1 */

struct saved saved;
static struct ui_saved file = {
    .path = FILE_NAME, .parts = { { &saved, sizeof(saved) } },
};

void saved_load(void)
{
    if (ui_saved_load_settings(&file) && saved.version == SAVED_VERSION &&
        saved.voice < VOICES && saved.sensitivity < SENSITIVITIES)
        return;
    saved = (struct saved){
        .version = SAVED_VERSION, .sensitivity = HEARS_NORMAL,
    };
    ui_saved_is_unchanged(&file);
}

void saved_store(void)
{
    ui_saved_store_settings(&file);
}
