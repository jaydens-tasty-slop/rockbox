/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What ui_shapes.c and ui_strokes.c use of plugin.h, for a small screen */
#ifndef TEST_SHAPES_PLUGIN_H
#define TEST_SHAPES_PLUGIN_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define HZ 100
#define LCD_WIDTH 100
#define LCD_HEIGHT 80
#define HAVE_TOUCHSCREEN
#define HAVE_NO_VOICE
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* RGB565, as the core packs it */
typedef uint16_t fb_data;
#define LCD_RGBPACK(r, g, b) \
    ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
#define RGB_UNPACK_RED(p)    ((((p) >> 8) & 0xf8) | (((p) >> 13) & 0x07))
#define RGB_UNPACK_GREEN(p)  ((((p) >> 3) & 0xfc) | (((p) >> 9) & 0x03))
#define RGB_UNPACK_BLUE(p)   ((((p) << 3) & 0xf8) | (((p) >> 2) & 0x07))

enum plugin_status { PLUGIN_OK, PLUGIN_USB_CONNECTED, PLUGIN_POWEROFF,
                     PLUGIN_GOTO_WPS, PLUGIN_GOTO_ROOT };
enum { FONT_UI };

struct frame_buffer_t { fb_data *fb_ptr; int stride; };
struct viewport { struct frame_buffer_t *buffer; };
struct plugin_api {
    struct viewport *(*lcd_set_viewport)(struct viewport *viewport);
    int (*strcmp)(const char *one, const char *other);
};
extern const struct plugin_api *rb;

#endif
