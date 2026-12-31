/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "state.h"
#include "lib/ui/ui_saved.h"

#define STATE_FILE    PLUGIN_APPS_DATA_DIR "/notes.dat"
#define STATE_MAGIC   0x4e4f5445
#define STATE_VERSION 1

struct notes_state state;
static struct ui_saved file = {
    .path = STATE_FILE, .parts = { { &state, sizeof(state) } },
};

static bool is_usable(void)
{
    return state.magic == STATE_MAGIC && state.version == STATE_VERSION &&
           state.size == sizeof(state) && state.ticked < TICKED_PLACES;
}

void state_load(void)
{
    if (!ui_saved_load(&file) || !is_usable()) {
        memset(&state, 0, sizeof(state));
        state.magic = STATE_MAGIC;
        state.version = STATE_VERSION;
        state.size = sizeof(state);
        ui_saved_is_unchanged(&file);
    }
    state.open_note[MAX_PATH - 1] = '\0';
}

void state_save(void)
{
    ui_saved_store(&file);
}
