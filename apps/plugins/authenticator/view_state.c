/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "view_state.h"
#include "accounts.h"
#include "zones.h"
#include "lib/ui/ui_saved.h"

#define VIEW_STATE_FILE    PLUGIN_APPS_DATA_DIR "/otp-view.dat"
#define VIEW_STATE_MAGIC   0x4f545056
#define VIEW_STATE_VERSION 2

struct view_state view_state;
static struct ui_saved file = {
    .path = VIEW_STATE_FILE,
    .parts = { { &view_state, sizeof(view_state) } },
};

void view_state_load(void)
{
    if (ui_saved_load(&file) && view_state.magic == VIEW_STATE_MAGIC &&
        view_state.version == VIEW_STATE_VERSION && view_state.account >= 0)
        return;
    /* where there are accounts already, otp.c asked for the zone */
    view_state = (struct view_state){
        .magic = VIEW_STATE_MAGIC, .version = VIEW_STATE_VERSION,
        .zone_is_chosen = accounts.has_file,
    };
    ui_saved_is_unchanged(&file);
}

void view_state_save(void)
{
    ui_saved_store(&file);
}

void view_state_zone_is_right(void)
{
    view_state.zone_is_chosen = 1;
    view_state.right_zone = accounts.zone;
    view_state_save();
}

bool view_state_zone_is_doubtful(void)
{
    return accounts.state == ACCOUNTS_READY && accounts.has_file &&
           zone_meant_by_old(accounts.zone) >= 0 &&
           accounts.zone != view_state.right_zone;
}
