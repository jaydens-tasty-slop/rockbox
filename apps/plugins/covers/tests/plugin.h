/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The part of the plugin API that these models use, for a PC. */
#ifndef COVERS_TEST_PLUGIN_H
#define COVERS_TEST_PLUGIN_H

#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#define LCD_WIDTH 240
#define PLUGIN_DATA_DIR "/rocks"
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))

typedef unsigned short ucschar_t;
struct mutex { int held; };

struct plugin_api {
    void *(*memcpy)(void *, const void *, size_t);
    void *(*memset)(void *, int, size_t);
    void (*qsort)(void *, size_t, size_t,
                  int (*)(const void *, const void *));
    uint32_t (*crc_32)(const void *, uint32_t, uint32_t);
    const unsigned char *(*utf8decode)(const unsigned char *, ucschar_t *);
    unsigned char *(*utf8encode)(unsigned long, unsigned char *);
    int (*open)(const char *, int, ...);
    int (*close)(int);
    ssize_t (*read)(int, void *, size_t);
    ssize_t (*write)(int, const void *, size_t);
    off_t (*lseek)(int, off_t, int);
    int (*remove)(const char *);
    void (*card_space)(unsigned long *total, unsigned long *free);
    void (*yield)(void);
    void (*mutex_init)(struct mutex *);
    void (*mutex_lock)(struct mutex *);
    void (*mutex_unlock)(struct mutex *);
};
extern const struct plugin_api *rb;

#endif
