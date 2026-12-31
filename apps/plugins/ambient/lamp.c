/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lamp: a light of any colour, and quiet moving pictures. */
#include "lamp.h"
#include "brightness.h"
#include "motion.h"
#include "state.h"
#include "plugintexts/ambient_english.h"

#define POLL_HZ 2

static void leave(enum plugin_status status)
{
    (void)status;
    state_save();
    brightness_give_back();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app lamp = {
        .name = "lamp", .first = &show_screen, .leave = leave,
        .poll = show_poll, .poll_hz = POLL_HZ, .own_backlight = true,
        .texts = &ambient_texts,
    };

    (void)parameter;
    motion_init();
    state_load();
    return ui_run(&lamp);
}
