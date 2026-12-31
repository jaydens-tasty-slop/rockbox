/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "options.h"
#include "lib/ui/ui_saved.h"

#define OPTIONS_MAGIC   0x54554e45
#define OPTIONS_VERSION 1

struct options options;
static struct ui_saved file = { .parts = { { &options, sizeof(options) } } };

static void set_defaults(const struct format *format)
{
    memset(&options, 0, sizeof(options));
    options.magic = OPTIONS_MAGIC;
    options.version = OPTIONS_VERSION;
    memcpy(options.values, format->option_defaults, format->option_count);
    if (format->import_options)
        format->import_options(options.values);
}

static bool is_usable(const struct format *format)
{
    bool usable = options.magic == OPTIONS_MAGIC &&
                  options.version == OPTIONS_VERSION &&
                  options.repeat < REPEATS_COUNT && options.shuffle <= 1;

    for (int i = 0; i < format->option_count; i++)
        usable = usable && options.values[i] < format->options[i].count;
    return usable;
}

void options_load(const struct format *format)
{
    bool is_read;

    file.path = format->settings_file;
    is_read = ui_saved_load_settings(&file);
    options.last_path[sizeof(options.last_path) - 1] = '\0';
    if (!is_read || !is_usable(format))
        set_defaults(format);
}

void options_save(void)
{
    ui_saved_store_settings(&file);
}
