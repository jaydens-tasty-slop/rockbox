/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Visualizer: shows the sound that is playing, as an instrument or for
 * pleasure. */
#include "plugin.h"
#include "options.h"
#include "show.h"
#include "sine.h"
#include "source.h"
#include "lib/ui/ui.h"
#include "plugintexts/visualizer_english.h"

static void leave(enum plugin_status status)
{
    (void)status;
    source_close();
    options_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app visualizer = {
        .name = "visualizer", .first = &show_screen, .leave = leave,
        .texts = &visualizer_texts,
    };

    (void)parameter;
    sine_init();
    options_load();
    show_apply_options();
    return ui_run(&visualizer);
}
