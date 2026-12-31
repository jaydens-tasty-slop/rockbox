/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dates in the player's language, with Rockbox's names of the weekdays and
 * months: "Wed 16 Dec", "Mi, 16. Dez". */
#ifndef PLUGIN_UI_DATE_H
#define PLUGIN_UI_DATE_H

#include "plugin.h"

#define UI_DATE_TEXT 48                 /* room for each of these */

/* weekday: 0 Sunday, as tm_wday; month: 0 January, as tm_mon */
const char *ui_weekday(int weekday);
const char *ui_month(int month);

void ui_format_day(char text[UI_DATE_TEXT], const struct tm *day);
void ui_format_day_year(char text[UI_DATE_TEXT], const struct tm *day);
/* "Wed 16" */
void ui_format_weekday_day(char text[UI_DATE_TEXT], const struct tm *day);
/* "Wed 16/12/2026"; `date` as the user has set it */
void ui_format_weekday_date(char text[UI_DATE_TEXT], const struct tm *day,
                            const char *date);

#endif
