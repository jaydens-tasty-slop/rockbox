/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "card.h"

struct card card;
struct tm card_today = { .tm_year = 126, .tm_mon = 11, .tm_mday = 23 };

static int card_open(const char *path, int flags, ...)
{
    assert(!card.is_open && (!card.exists || !strcmp(path, card.path)));
    if (!card.has_folder || (!card.exists && !(flags & O_CREAT)))
    {
        errno = EACCES;
        return -1;
    }
    card.exists = card.is_open = true;
    snprintf(card.path, sizeof(card.path), "%s", path);
    return 3;
}

static int card_close(int file)
{
    assert(file == 3 && card.is_open);
    card.is_open = false;
    errno = ENOSPC;
    return card.close_fails ? -1 : 0;
}

static ssize_t card_write(int file, const void *bytes, size_t size)
{
    int fits = card.room - card.size;

    assert(file == 3 && card.is_open);
    fits = fits < (int)size ? fits : (int)size;
    memcpy(card.bytes + card.size, bytes, fits);
    card.size += fits;
    if (fits < (int)size)
        errno = ENOSPC;
    return fits;
}

static int card_remove(const char *path)
{
    assert(!card.is_open && (!card.exists || !strcmp(path, card.path)));
    card.exists = false;
    card.size = 0;
    return 0;
}

static int card_ftruncate(int file, off_t length)
{
    assert(file == 3 && card.is_open && length <= card.size);
    card.size = length;
    return 0;
}

static off_t card_size(int file)
{
    assert(file == 3);
    return card.size;
}

static int card_mkdir(const char *path)
{
    (void)path;
    card.has_folder = true;
    return 0;
}

static bool card_has_folder(const char *path)
{
    (void)path;
    return card.has_folder;
}

static struct tm *card_time(void)
{
    return &card_today;
}

const struct plugin_api card_api = {
    card_open, card_close, card_write, card_remove, card_ftruncate, card_size,
    card_mkdir, card_has_folder, card_time, snprintf, strlen, memcpy,
};
const struct plugin_api *rb = &card_api;

void card_empty(int room)
{
    memset(&card, 0, sizeof(card));
    card.room = room;
}
