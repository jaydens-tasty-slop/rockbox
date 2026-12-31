/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What pacing.c uses of plugin.h */
#include <stdbool.h>
#include <stdint.h>

#define HZ 100
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
