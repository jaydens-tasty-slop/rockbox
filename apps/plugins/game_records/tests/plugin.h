/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The part of the plugin API that saving a game uses, for a PC (card.h) */
#ifndef GAME_RECORDS_TEST_PLUGIN_H
#define GAME_RECORDS_TEST_PLUGIN_H

#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include <time.h>

struct plugin_api
{
    int (*open)(const char *path, int flags, ...);
    int (*close)(int file);
    ssize_t (*write)(int file, const void *bytes, size_t size);
    int (*remove)(const char *path);
    int (*ftruncate)(int file, off_t length);
    off_t (*ffilesize)(int file);
    int (*mkdir)(const char *path);
    bool (*dir_exists)(const char *path);
    struct tm *(*get_time)(void);
    int (*snprintf)(char *out, size_t size, const char *format, ...);
    size_t (*strlen)(const char *string);
    void *(*memcpy)(void *to, const void *from, size_t size);
};

extern const struct plugin_api *rb;

#endif /* GAME_RECORDS_TEST_PLUGIN_H */
