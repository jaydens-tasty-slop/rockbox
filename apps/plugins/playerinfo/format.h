/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Numbers as people read them. Each fills `text` and returns it. */
#ifndef PLAYERINFO_FORMAT_H
#define PLAYERINFO_FORMAT_H

#include "plugin.h"

/* "7 h 20 min", "3 days 4 h", "45 s" */
char *format_rough_duration(char *text, size_t size, uint32_t seconds);
/* "4.12 V" */
char *format_volts(char *text, size_t size, int millivolts);

/* When something was done; all zero: never, or there is no clock */
struct moment { unsigned char year, month, day, hour, minute; };
struct moment moment_now(void);
bool moment_is_set(const struct moment *moment);
/* "22 Dec", and the time if it was today */
char *format_moment(char *text, size_t size, const struct moment *moment);

#endif
