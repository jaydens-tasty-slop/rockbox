/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the two formats and their engines use of plugin.h; app.c is behind
 * it */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>

#define HZ 100
#define MAX_PATH 260
#define O_RDONLY 0
#define ROCKBOX_DIR "/.rockbox"
#define PLUGIN_DATA_DIR ROCKBOX_DIR "/rocks.data"
#define IBSS_ATTR
#define ICODE_ATTR
#define ICONST_ATTR
#define LIKELY(fact) (fact)
#define UNLIKELY(fact) (fact)
#define ATTRIBUTE_PRINTF(format, first)
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ALIGN_BUFFER(memory, size, alignment) do { \
    size_t past = -(uintptr_t)(memory) % (alignment); \
    (memory) = (void *)((char *)(memory) + past); \
    (size) -= past; \
} while (0)

/* the C library's may be macros, which rb->... can't be */
#undef strchr
#undef strrchr
#undef strstr

enum plugin_status { PLUGIN_OK };

struct dsp_config;
struct dsp_buffer;

struct plugin_api {
    int (*open)(const char *path, int flags, ...);
    int (*close)(int file);
    ssize_t (*read)(int file, void *data, size_t size);
    ssize_t (*write)(int file, const void *data, size_t size);
    off_t (*lseek)(int file, off_t offset, int whence);
    off_t (*ffilesize)(int file);
    int (*read_line)(int file, char *line, int size);
    bool (*file_exists)(const char *path);

    int (*snprintf)(char *text, size_t size, const char *format, ...);
    int (*vsnprintf)(char *text, size_t size, const char *format,
                     va_list arguments);
    int (*fdprintf)(int file, const char *format, ...);
    size_t (*strlen)(const char *text);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    char *(*strcpy)(char *to, const char *from);
    char *(*strncpy)(char *to, const char *from, size_t size);
    char *(*strcat)(char *to, const char *from);
    char *(*strrchr)(const char *text, int c);
    char *(*strstr)(const char *text, const char *wanted);
    int (*strcmp)(const char *one, const char *other);
    int (*strncmp)(const char *one, const char *other, size_t size);
    int (*strcasecmp)(const char *one, const char *other);
    int (*atoi)(const char *text);
    void *(*memset)(void *to, int value, size_t size);
    unsigned char *(*utf8encode)(unsigned long character,
                                 unsigned char *text);
    int (*rand)(void);
    void (*srand)(unsigned seed);
    void (*qsort)(void *items, size_t count, size_t size,
                  int (*compare)(const void *, const void *));
    void (*splash)(int ticks, const char *text);

    struct dsp_config *(*dsp_get_config)(int index);
    intptr_t (*dsp_configure)(struct dsp_config *dsp, unsigned setting,
                              intptr_t value);
    void (*dsp_process)(struct dsp_config *dsp, struct dsp_buffer *from,
                        struct dsp_buffer *to, bool yield);
};
extern const struct plugin_api *rb;

enum plugin_status plugin_start(const void *parameter);

#endif
