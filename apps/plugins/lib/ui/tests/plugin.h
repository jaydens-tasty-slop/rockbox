/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The part of the plugin API that the texts take, for a PC */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#define ALIGN_DOWN(n, a) ((n) / (a) * (a))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define FONT_UI 0

typedef unsigned short ucschar_t;

struct test_api {
    ssize_t (*read)(int file, void *data, size_t size);
    off_t (*lseek)(int file, off_t offset, int whence);
    int (*memcmp)(const void *a, const void *b, size_t size);
    uint32_t (*crc_32r)(const void *data, uint32_t size, uint32_t start);
    size_t (*strlen)(const char *text);
    void *(*memcpy)(void *to, const void *from, size_t size);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    const unsigned char *(*utf8decode)(const unsigned char *text, ucschar_t *c);
    unsigned char *(*utf8encode)(unsigned long c, unsigned char *text);
    ucschar_t *(*bidi_l2v)(const unsigned char *text, int orientation);
    int (*font_getstringsize)(const unsigned char *text, int *width,
                              int *height, int font);
};
extern const struct test_api *rb;

#endif
