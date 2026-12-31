/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"
#include "lib/ui/ui_saved.h"

#define SAVED_FILE    PLUGIN_DATA_DIR "/playerinfo.dat"
#define SAVED_VERSION 1

struct saved saved;
static uint32_t sum;                    /* the checksum behind it */
static struct ui_saved file = {
    .path = SAVED_FILE,
    .parts = { { &saved, sizeof(saved) }, { &sum, sizeof(sum) } },
};

static uint32_t checksum(void)
{
    return rb->crc_32(&saved, sizeof(saved), 0xffffffff);
}

void saved_load(void)
{
    bool is_good = ui_saved_load(&file) && saved.version == SAVED_VERSION &&
                   sum == checksum();

    if (!is_good) {
        rb->memset(&saved, 0, sizeof(saved));
        saved.version = SAVED_VERSION;
        sum = checksum();
        ui_saved_is_unchanged(&file);
    }
}

void saved_store(void)
{
    sum = checksum();
    ui_saved_store(&file);
}
