/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Periodic Table: its menu and its start. */
#include "app.h"
#include "plugintexts/periodic_table_english.h"

void table_menu(void)
{
    enum { ENTRY_FIND, ENTRY_COLORS };
    const char *const entries[] = {
        ui_tr(PERIODIC_FIND_ELEMENT), ui_tr(PERIODIC_COLOURS),
    };
    const struct ui_app_menu menu = {
        .title = ui_tr(PERIODIC_NAME),
        .entries = entries, .count = ARRAYLEN(entries),
        .help = ui_tr(PERIODIC_HELP), .about = ui_tr(PERIODIC_ABOUT),
    };

    int chosen = ui_app_menu(&menu);

    share_colors();                     /* the appearance may have changed */
    switch (chosen) {
    case ENTRY_FIND:
        open_find();
        break;
    case ENTRY_COLORS:
        ui_push(&colors_screen);
        break;
    default:
        break;
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app periodic_table = {
        .name = "periodic_table", .first = &table_screen,
        .texts = &periodic_table_texts,
    };

    (void)parameter;
    return ui_run(&periodic_table);
}
