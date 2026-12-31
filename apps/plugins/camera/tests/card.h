/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A card for the tests: it can be full after so many bytes, as a FAT card
 * is: what fits is written, and what is cut off is free again. */
#ifndef TEST_CARD_H
#define TEST_CARD_H

#include "plugin.h"
#include <sys/stat.h>

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            abort(); \
        } \
    } while (0)

static volatile long test_tick;
static off_t card_size = (off_t)1 << 40;        /* for each file */

static ssize_t card_write(int file, const void *data, size_t size)
{
    off_t at = lseek(file, 0, SEEK_CUR);
    struct stat status;

    fstat(file, &status);
    off_t end = MAX(card_size, status.st_size);
    if (at >= end)
        return size ? -1 : 0;
    return write(file, data, MIN((off_t)size, end - at));
}

static size_t copy_text(char *to, const char *from, size_t size)
{
    snprintf(to, size, "%s", from);
    return strlen(from);
}

static const struct plugin_api test_api = {
    .current_tick = &test_tick, .open = open, .close = close, .read = read,
    .write = card_write, .lseek = lseek, .ftruncate = ftruncate, .remove = remove,
    .strlcpy = copy_text, .memcmp = memcmp,
    .snprintf = snprintf,
};
const struct plugin_api *rb = &test_api;

/* A generator that gives the same on every PC */
static uint32_t random_state = 1;
static uint32_t random_number(uint32_t limit)
{
    random_state = random_state * 1103515245 + 12345;
    return (random_state >> 8) % limit;
}

#endif
