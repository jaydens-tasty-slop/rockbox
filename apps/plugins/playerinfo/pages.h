/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The app's screens, and what they draw alike. */
#ifndef PLAYERINFO_PAGES_H
#define PLAYERINFO_PAGES_H

#include "lib/ui/ui.h"
#include "lib/ui/ui_mirror.h"
#include "battery.h"
#include "charts.h"
#include "format.h"
#include "hardware.h"
#include "lib/ui/ui_job.h"
#include "plugintexts/playerinfo.h"
#include "saved.h"

/* Each opens a screen on top of the present one */
void battery_open(void);
void storage_open(void);
void folders_open(void);
void tidy_open(void);
void listening_open(void);
void hardware_open(void);
/* Save the report and say where it is */
void save_report(void);

/* The menu of every screen: true if the event was for it */
bool menu_event(const struct ui_event *event);

/* ---- common pieces (pieces.c) ---- */

/* "12.3" large with "GB" small after it. digits NULL: only the text. */
void draw_value(struct rect r, const char *digits, const char *unit,
                ui_color color, enum ui_align align);
/* A battery on its side, as full as percent says */
void draw_battery(struct rect r, int percent, ui_color color);
ui_color battery_color(const struct battery_reading *reading);

/* A row of a list: a label and a value, and under them a bar as long as
 * value is of max. bar_row_height() is the row's height. */
struct bar_row {
    const char *label, *value_text;
    uint64_t value, max;
    ui_color color;
};
void draw_bar_row(struct rect r, const struct bar_row *row);
int bar_row_height(void);

/* A row with a small label over a value that has the whole width */
void draw_fact_row(struct rect r, const char *label, const char *value);
int fact_row_height(void);

#endif
