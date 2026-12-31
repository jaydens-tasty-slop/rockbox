/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files under test use of plugin.h, on a PC: the card is the
 * directory the test runs in. */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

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
#include <unistd.h>

/* the newest C libraries have macros for these */
#undef strchr
#undef strrchr

#define MAX_PATH 260
#define FONT_UI 0
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

typedef uint32_t ucschar_t;
struct font { int unused; };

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
    int (*mkdir)(const char *path);
    bool (*file_exists)(const char *path);
    bool (*dir_exists)(const char *path);
    int (*snprintf)(char *to, size_t size, const char *format, ...);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    size_t (*strlcat)(char *to, const char *from, size_t size);
    char *(*strcpy)(char *to, const char *from);
    size_t (*strlen)(const char *text);
    int (*strcmp)(const char *a, const char *b);
    int (*strcasecmp)(const char *a, const char *b);
    char *(*strchr)(const char *text, int c);
    char *(*strrchr)(const char *text, int c);
    int (*memcmp)(const void *a, const void *b, size_t size);
    uint32_t (*crc_32)(const void *data, uint32_t size, uint32_t start);
    unsigned char *(*iso_decode)(const unsigned char *from, unsigned char *to,
                                 int codepage, int count);
    const unsigned char *(*utf8decode)(const unsigned char *text,
                                       ucschar_t *code);
    struct font *(*font_get)(int font);
    int (*font_get_width)(struct font *font, ucschar_t code);
};
extern const struct test_api *rb;

#endif
