/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Numbers as people read them, beside those of lib/ui/ui_format.h. Each
 * fills `text` and returns it. */
#ifndef FILETOOLS_NUMBERS_H
#define FILETOOLS_NUMBERS_H

#include "lib/ui/ui_format.h"

/* "20,000" */
char *format_number(char *text, size_t size, unsigned number);
/* "20,000 files"; `plural` is for ui_plural(), its texts with a %s for the
 * number */
char *format_amount(char *text, size_t size, unsigned count, int plural);
/* "22 Dec 2026, 14:05", the time by the player's setting */
char *format_file_time(char *text, size_t size, time_t time);

#endif
