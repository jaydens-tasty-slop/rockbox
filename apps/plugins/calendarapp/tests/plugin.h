/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files under test use of plugin.h, on a PC: the card is the
 * directory the test runs in. */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define MAX_PATH 260
#define HZ 100
#define PLUGIN_APPS_DATA_DIR "/data"
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define TIME_BEFORE(a, b) ((long)((a) - (b)) < 0)
#define ALIGN_BUFFER(pointer, size, align) do { \
        size_t gap = -(uintptr_t)(pointer) & ((align) - 1); \
        (pointer) = (void *)((char *)(pointer) + gap); \
        (size) = ((size) - gap) & ~((align) - 1); \
    } while (0)

struct test_api {
    int (*open)(const char *path, int flags, ...);
    ssize_t (*read)(int file, void *data, size_t size);
    ssize_t (*write)(int file, const void *data, size_t size);
    off_t (*lseek)(int file, off_t offset, int whence);
    off_t (*ffilesize)(int file);
    int (*ftruncate)(int file, off_t size);
    int (*close)(int file);
    int (*rename)(const char *from, const char *to);
    int (*remove)(const char *path);
    bool (*file_exists)(const char *path);
    DIR *(*opendir)(const char *path);
    struct dirent *(*readdir)(DIR *directory);
    int (*closedir)(DIR *directory);
    int (*snprintf)(char *to, size_t size, const char *format, ...);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    size_t (*strlcat)(char *to, const char *from, size_t size);
    char *(*strcpy)(char *to, const char *from);
    size_t (*strlen)(const char *text);
    int (*strcmp)(const char *a, const char *b);
    int (*strcasecmp)(const char *a, const char *b);
    int (*strncasecmp)(const char *a, const char *b, size_t length);
    int (*memcmp)(const void *a, const void *b, size_t size);
    uint32_t (*crc_32)(const void *data, uint32_t size, uint32_t start);
    int (*rand)(void);
    struct tm *(*get_time)(void);
    long *current_tick;
};
extern const struct test_api *rb;

#endif
