/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "options.h"
#include "lang.h"
#include "source.h"
#include "views.h"
#include "lib/ui/ui.h"
#include "lib/ui/ui_saved.h"

#define OPTIONS_FILE    PLUGIN_DATA_DIR "/visualizer.dat"
#define OPTIONS_VERSION 1
#define MAX_VALUES      5

struct options options;
static struct ui_saved file = {
    .path = OPTIONS_FILE, .parts = { { &options, sizeof(options) } },
};

static const struct {
    ui_text_id name;
    ui_text_id values[MAX_VALUES];
    uint8_t count, initial;
} choices[OPTION_COUNT] = {
    [OPTION_SPEED] = { VISUALIZER_SPEED,
        { LANG_SLOW, LANG_NORMAL, LANG_FAST }, 3, SPEED_NORMAL },
    [OPTION_SCALE] = { LANG_PM_SCALE,
        { VISUALIZER_DECIBELS, VISUALIZER_LINEAR }, 2, SCALE_DECIBELS },
    [OPTION_RANGE] = { VISUALIZER_RANGE,
        { VISUALIZER_48_DB, VISUALIZER_72_DB, VISUALIZER_96_DB }, 3, 1 },
    [OPTION_FREQUENCIES] = { VISUALIZER_FREQUENCIES,
        { VISUALIZER_LOGARITHMIC, VISUALIZER_LINEAR }, 2,
        FREQUENCIES_LOGARITHMIC },
    [OPTION_WINDOW] = { VISUALIZER_WINDOW,
        { VISUALIZER_HANN, VISUALIZER_HAMMING, VISUALIZER_BLACKMAN,
          VISUALIZER_FLAT_TOP }, 4, 0 },
    [OPTION_SCOPE_TIME] = { VISUALIZER_SCOPE_TIME,
        { VISUALIZER_5_MS, VISUALIZER_10_MS, VISUALIZER_20_MS }, 3, 1 },
    [OPTION_SCOPE_HEIGHT] = { VISUALIZER_SCOPE_HEIGHT,
        { VISUALIZER_AUTOMATIC, VISUALIZER_X1, VISUALIZER_X2, VISUALIZER_X4,
          VISUALIZER_X8 }, 5, HEIGHT_AUTOMATIC },
    [OPTION_COLORS] = { VISUALIZER_COLOURS,
        { VISUALIZER_AMBER, VISUALIZER_LAGOON, VISUALIZER_ORCHID,
          VISUALIZER_MEADOW, VISUALIZER_PLAIN }, 5, 0 },
    [OPTION_AWAKE] = { VISUALIZER_SCREEN_STAYS_ON,
        { LANG_SET_BOOL_NO, LANG_SET_BOOL_YES }, 2, 1 },
};

/* ---- the file ---- */

static void set_defaults(void)
{
    options = (struct options){ .version = OPTIONS_VERSION,
                                .view = VIEW_SPECTRUM };
    for (int i = 0; i < OPTION_COUNT; i++)
        options.values[i] = choices[i].initial;
}

static bool options_are_valid(void)
{
    if (options.version != OPTIONS_VERSION || options.view >= VIEW_COUNT)
        return false;
    for (int i = 0; i < OPTION_COUNT; i++)
        if (options.values[i] >= choices[i].count)
            return false;
    for (int i = 0; i < VIEW_COUNT; i++)
        if (options.styles[i] >= views[i]->style_count)
            return false;
    return true;
}

void options_load(void)
{
    if (!ui_saved_load_settings(&file) || !options_are_valid())
        set_defaults();
}

void options_save(void)
{
    ui_saved_store_settings(&file);
}

/* ---- the menu ---- */

static int choose(int option)
{
    const char *values[MAX_VALUES];

    ui_tr_all(values, choices[option].values, choices[option].count);
    return ui_choose(ui_tr(choices[option].name), values,
                     choices[option].count, options.values[option]);
}

void options_menu(void)
{
    static char labels[OPTION_COUNT][56];
    static const char *entries[OPTION_COUNT];
    const struct ui_app_menu menu = {
        .title = ui_tr(VISUALIZER_NAME), .entries = entries,
        .count = OPTION_COUNT, .help = ui_tr(VISUALIZER_HELP),
        .help_part = ui_tr(VISUALIZER_KEYS_HELP),
    };
    int chosen;

    do {
        for (int i = 0; i < OPTION_COUNT; i++) {
            rb->snprintf(labels[i], sizeof(labels[i]), "%s: %s",
                         ui_tr(choices[i].name),
                         ui_tr(choices[i].values[options.values[i]]));
            entries[i] = labels[i];
        }
        chosen = ui_app_menu(&menu);
        if (chosen >= 0) {
            int value = choose(chosen);
            if (value >= 0)
                options.values[chosen] = value;
        }
    } while (chosen >= 0);
}
