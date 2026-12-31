/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the camera's writers take from the plugin API, for the PC. The card
 * is a folder of the PC's; card.h can make it full. */
#ifndef HOST_PLUGIN_H
#define HOST_PLUGIN_H

#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define HZ          100
#define TIME_BEFORE(a, b) ((a) < (b))
#define MAX_PATH    260

typedef uint16_t fb_data;
#define RGB565              565
#define RGB565SWAPPED       3553
#ifndef LCD_PIXELFORMAT
#define LCD_PIXELFORMAT     RGB565
#endif

struct plugin_api {
    volatile long *current_tick;
    int (*open)(const char *path, int flags, ...);
    int (*close)(int file);
    ssize_t (*read)(int file, void *data, size_t size);
    ssize_t (*write)(int file, const void *data, size_t size);
    off_t (*lseek)(int file, off_t offset, int whence);
    int (*remove)(const char *path);
    int (*ftruncate)(int file, off_t size);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    int (*memcmp)(const void *a, const void *b, size_t size);
    int (*snprintf)(char *text, size_t size, const char *format, ...);
};
extern const struct plugin_api *rb;

#endif
