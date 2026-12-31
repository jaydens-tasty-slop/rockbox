/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What ui_files.c and the apps under test need of the real plugin.h */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include "core.h"
#include "file.h"
#include "lang.h"

#undef current_tick
#define PLUGIN_APPS_DATA_DIR ""         /* the card's root is its only folder */
#define PLUGIN_DATA_DIR ""
#define PLUGIN_GAMES_DATA_DIR ""

enum { FONT_SYSFIXED, FONT_UI };
enum { SOUND_MIC_GAIN };
enum { LCD_WIDTH = 128, LCD_HEIGHT = 160 };

struct tm;
struct user_settings { int rec_mic_gain; };
typedef struct folder DIR;
struct dirent { char d_name[MAX_PATH]; };

struct plugin_api {
    int (*open)(const char *path, int flags, ...);
    int (*close)(int file);
    ssize_t (*read)(int file, void *data, size_t size);
    ssize_t (*write)(int file, const void *data, size_t size);
    off_t (*lseek)(int file, off_t offset, int whence);
    off_t (*ffilesize)(int file);
    int (*ftruncate)(int file, off_t size);
    int (*remove)(const char *path);
    int (*rename)(const char *from, const char *to);
    int (*mkdir)(const char *path);
    bool (*dir_exists)(const char *path);
    bool (*file_exists)(const char *path);
    int (*fdprintf)(int file, const char *format, ...);
    int (*creat)(const char *path);
    int (*read_line)(int file, char *line, int size);
    DIR *(*opendir)(const char *path);
    struct dirent *(*readdir)(DIR *folder);
    int (*closedir)(DIR *folder);
    int (*snprintf)(char *text, size_t size, const char *format, ...);
    size_t (*strlen)(const char *text);
    char *(*strcat)(char *to, const char *from);
    char *(*strrchr)(const char *text, int c);
    char *(*strchr)(const char *text, int c);
    int (*strcmp)(const char *a, const char *b);
    int (*strncmp)(const char *a, const char *b, size_t length);
    int (*atoi)(const char *text);
    bool (*settings_parseline)(char *line, char **name, char **value);
    char *(*plugin_get_current_filename)(void);
    void *(*memcpy)(void *to, const void *from, size_t size);
    void *(*memmove)(void *to, const void *from, size_t size);
    void *(*memset)(void *to, int value, size_t size);
    char *(*strcpy)(char *to, const char *from);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    size_t (*strlcat)(char *to, const char *from, size_t size);
    int (*strcasecmp)(const char *a, const char *b);
    int (*strncasecmp)(const char *a, const char *b, size_t length);
    int (*memcmp)(const void *a, const void *b, size_t size);
    uint32_t (*crc_32)(const void *data, uint32_t size, uint32_t crc);
    int (*rand)(void);
    struct tm *(*get_time)(void);
    const char *(*str)(int id);
    const struct user_settings *global_settings;
    int (*sound_min)(int setting);
    int (*sound_max)(int setting);
    long *current_tick;
    void (*splash)(int ticks, const char *text);
    /* highscore.c shows the scores as well: no test does */
    void (*lcd_clear_display)(void);
    void (*lcd_update)(void);
    void (*lcd_setfont)(int font);
    int (*lcd_getstringsize)(const char *text, int *width, int *height);
    void (*lcd_putsxy)(int x, int y, const char *text);
    void (*lcd_putsxyf)(int x, int y, const char *format, ...);
    void (*lcd_hline)(int from, int to, int y);
    void (*button_clear_queue)(void);
    long (*button_get)(bool wait);
    void (*sleep)(int ticks);
    bool (*is_backlight_on)(bool ignore_always_off);
    bool (*usb_inserted)(void);
};
extern const struct plugin_api *rb;

#endif
