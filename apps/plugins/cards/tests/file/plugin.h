/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What blackjack.c, card_save.c and their part of lib/ use of plugin.h, on a
 * PC. The card is the folder the test runs in. */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#define HZ 100
#define HAVE_MODERN_PLUGINS
#define MAX_PATH 260
#define PLUGIN_DATA_DIR "."
#define PLUGIN_GAMES_DATA_DIR "."
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define DEBUGF(...) do { } while (0)
#define LCD_WIDTH 128           /* for highscore_show(), which isn't called */
#define LCD_HEIGHT 160
enum { FONT_SYSFIXED, FONT_UI };

enum plugin_status { PLUGIN_OK, PLUGIN_USB_CONNECTED,
                     PLUGIN_POWEROFF };

struct test_api {
    int (*open)(const char *path, int flags, ...);
    ssize_t (*read)(int file, void *data, size_t size);
    ssize_t (*write)(int file, const void *data, size_t size);
    int (*close)(int file);
    off_t (*lseek)(int file, off_t offset, int whence);
    off_t (*ffilesize)(int file);
    int (*ftruncate)(int file, off_t size);
    int (*remove)(const char *path);
    int (*rename)(const char *from, const char *to);
    bool (*file_exists)(const char *path);
    int (*read_line)(int file, char *line, int size);
    bool (*settings_parseline)(char *line, char **name, char **value);
    uint32_t (*crc_32)(const void *data, uint32_t size, uint32_t start);
    int (*snprintf)(char *to, size_t size, const char *format, ...);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    size_t (*strlen)(const char *text);
    void *(*memset)(void *to, int value, size_t size);
    void *(*memcpy)(void *to, const void *from, size_t size);
    int (*memcmp)(const void *a, const void *b, size_t size);
    int (*atoi)(const char *text);
    long *current_tick;
    void (*lcd_clear_display)(void);
    void (*lcd_update)(void);
    void (*lcd_setfont)(int font);
    int (*lcd_getstringsize)(const char *text, int *w, int *h);
    void (*lcd_putsxy)(int x, int y, const char *text);
    void (*lcd_putsxyf)(int x, int y, const char *format, ...);
    void (*lcd_hline)(int x1, int x2, int y);
    void (*splash)(int ticks, const char *text);
    void (*sleep)(int ticks);
    void (*button_clear_queue)(void);
    long (*button_get)(bool block);
};
extern const struct test_api *rb;

#endif
