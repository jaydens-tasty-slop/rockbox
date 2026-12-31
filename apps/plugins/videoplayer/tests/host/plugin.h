/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What video.c and the demuxers take from the plugin API, for the PC */
#ifndef HOST_PLUGIN_H
#define HOST_PLUGIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
#define ALIGN_UP(n, to) (((n) + (to) - 1) / (to) * (to))
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define NO_INLINE   __attribute__((noinline))

typedef uint16_t fb_data;
#define RGB565              565
#define RGB565SWAPPED       3553
#define LCD_PIXELFORMAT     RGB565
#define FB_RGBPACK(r, g, b) \
    ((fb_data)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

struct frame_buffer_t { fb_data *fb_ptr; };
struct viewport { struct frame_buffer_t *buffer; };

struct plugin_api {
    struct viewport *(*lcd_set_viewport)(struct viewport *vp);
    void *(*memset)(void *dst, int c, size_t size);
    int (*snprintf)(char *buf, size_t size, const char *fmt, ...);
    void *(*memcpy)(void *dst, const void *src, size_t size);
    void *(*memmove)(void *dst, const void *src, size_t size);
    int (*memcmp)(const void *a, const void *b, size_t size);
    char *(*strcpy)(char *dst, const char *src);
    size_t (*strlcpy)(char *dst, const char *src, size_t size);
    size_t (*strlen)(const char *s);
    int (*strcmp)(const char *a, const char *b);
    int (*strncmp)(const char *a, const char *b, size_t size);
    off_t (*lseek)(int fd, off_t offset, int whence);
    ssize_t (*read)(int fd, void *buf, size_t size);
    off_t (*ffilesize)(int fd);
#ifdef HAVE_LCD_PALETTE
    void (*lcd_clear_display)(void);
    void (*lcd_bitmap)(const fb_data *src, int x, int y, int width, int height);
    void (*lcd_bitmap_part)(const fb_data *src, int src_x, int src_y,
                            int stride, int x, int y, int width, int height);
#endif
};
extern const struct plugin_api *rb;

#endif
