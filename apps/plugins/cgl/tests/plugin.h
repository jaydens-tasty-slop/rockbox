/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the library and the games take from Rockbox's plugin.h, for a PC */
#ifndef HOST_PLUGIN_H
#define HOST_PLUGIN_H
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct plugin_api {
    size_t (*strlen)(const char *);
    char *(*strchr)(const char *, int);
    char *(*strcpy)(char *, const char *);
    char *(*strncpy)(char *, const char *, size_t);
    char *(*strcat)(char *, const char *);
    int (*snprintf)(char *, size_t, const char *, ...);
    int (*vsnprintf)(char *, size_t, const char *, va_list);
};
extern const struct plugin_api *rb;
#endif
