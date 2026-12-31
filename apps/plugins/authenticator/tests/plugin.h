/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files under test use of plugin.h, on a PC. The card is a
 * directory. */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <endian.h>
#include <fcntl.h>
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
    int (*remove)(const char *path);
    int (*rename)(const char *from, const char *to);
    bool (*file_exists)(const char *path);
    int (*read_line)(int file, char *line, int size);
    uint32_t (*crc_32)(const void *data, uint32_t size, uint32_t start);
    int (*snprintf)(char *to, size_t size, const char *format, ...);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    size_t (*strlen)(const char *text);
    int (*strcmp)(const char *a, const char *b);
    int (*strncmp)(const char *a, const char *b, size_t length);
    int (*strcasecmp)(const char *a, const char *b);
    int (*strncasecmp)(const char *a, const char *b, size_t length);
    char *(*strchr)(const char *text, int c);
    char *(*strrchr)(const char *text, int c);
    int (*memcmp)(const void *a, const void *b, size_t size);
    int (*atoi)(const char *text);
    struct tm *(*get_time)(void);
    time_t (*mktime)(struct tm *time);
    struct tm *(*gmtime_r)(const time_t *time, struct tm *tm);
    int (*set_time)(const struct tm *time);
    long *current_tick;
};
extern const struct test_api *rb;

#endif
