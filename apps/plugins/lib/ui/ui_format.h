/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Times and sizes as people read them, in their language. Each fills `text` and returns it. */
#ifndef PLUGIN_UI_FORMAT_H
#define PLUGIN_UI_FORMAT_H

#include "plugin.h"

#define UI_AN_HOUR 3600                 /* seconds */

/* How long: "4:05", from an hour on "1:15:03" */
char *ui_format_seconds(char *text, size_t size, int seconds);

/* The time of day, by the player's setting: "14:05", or "2:05 PM". Where
 * it is drawn without a date, ui_say_times_of_day(true) comes before. */
char *ui_format_clock(char *text, size_t size, int hour, int minute);
/* The same in two: "2:05" in text, and AM or PM is returned, else "" */
const char *ui_format_clock_split(char *text, size_t size, int hour,
                                  int minute);
/* The hour alone, for a clock drawn in parts: 14, or 2 */
int ui_clock_hour(int hour);

/* "12.3 GB"; 1 KB is 1024 bytes, as elsewhere in Rockbox */
char *ui_format_bytes(char *text, size_t size, uint64_t bytes);
/* The same in two: "12.3" in text, and the unit is returned */
const char *ui_format_bytes_split(char *text, size_t size, uint64_t bytes);

#endif
