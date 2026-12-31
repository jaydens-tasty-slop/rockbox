/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card.h"
#include <assert.h>
#include <stdio.h>

#define FILES     4
#define FILE_SIZE (8 * 1024 * 1024)

struct card_file {
    char name[64];
    unsigned char *data;
    int length;                 /* as the open file knows it */
    int length_on_card;
    int position;
    bool is_open;
};

static struct card_file files[FILES];
static int writes_left = -1;
static unsigned long free_kib = 1000000;

void card_clear(void)
{
    for (int i = 0; i < FILES; i++) {
        free(files[i].data);
        files[i] = (struct card_file){ .data = calloc(1, FILE_SIZE) };
    }
    writes_left = -1;
}

void card_cut_power_after(int writes) { writes_left = writes; }
bool card_lost_power(void)            { return writes_left == 0; }
void card_set_free(unsigned long kib) { free_kib = kib; }

void card_restart(void)
{
    for (int i = 0; i < FILES; i++) {
        files[i].is_open = false;
        files[i].length = files[i].length_on_card;
    }
    writes_left = -1;
}

int card_open_files(void)
{
    int count = 0;

    for (int i = 0; i < FILES; i++)
        count += files[i].is_open;
    return count;
}

/* true: it reached the card */
static bool use_power(void)
{
    if (writes_left > 0)
        writes_left--;
    return writes_left != 0;
}

static struct card_file *find(const char *name)
{
    for (int i = 0; i < FILES; i++)
        if (strcmp(files[i].name, name) == 0)
            return &files[i];
    return NULL;
}

static int fake_open(const char *name, int flags, ...)
{
    struct card_file *file = find(name);

    if (!file && flags & O_CREAT) {
        file = find("");
        assert(file);
        snprintf(file->name, sizeof(file->name), "%s", name);
    }
    if (!file)
        return -1;
    assert(!file->is_open);
    file->is_open = true;
    file->position = 0;
    if (flags & O_TRUNC && use_power())
        file->length = file->length_on_card = 0;
    return file - files;
}

static int fake_close(int fd)
{
    assert(files[fd].is_open);
    files[fd].is_open = false;
    if (use_power())
        files[fd].length_on_card = files[fd].length;
    return 0;
}

static ssize_t fake_read(int fd, void *data, size_t size)
{
    struct card_file *file = &files[fd];
    int count = MIN((int)size, file->length - file->position);

    assert(file->is_open);
    memcpy(data, file->data + file->position, count);
    file->position += count;
    return count;
}

static ssize_t fake_write(int fd, const void *data, size_t size)
{
    struct card_file *file = &files[fd];

    assert(file->is_open && file->position + size <= FILE_SIZE);
    if (use_power())
        memcpy(file->data + file->position, data, size);
    file->position += size;
    file->length = MAX(file->length, file->position);
    return size;
}

static off_t fake_lseek(int fd, off_t offset, int whence)
{
    struct card_file *file = &files[fd];
    off_t to = whence == SEEK_END ? file->length + offset : offset;

    if (to < 0 || to > file->length)    /* Rockbox doesn't go further */
        return -1;
    return file->position = to;
}

static int fake_remove(const char *name)
{
    struct card_file *file = find(name);

    if (file)
        file->name[0] = '\0';
    return 0;
}

static void fake_card_space(unsigned long *total, unsigned long *free)
{
    *total = 2000000;
    *free = free_kib;
}

static uint32_t fake_crc_32(const void *data, uint32_t length, uint32_t sum)
{
    const unsigned char *bytes = data;

    while (length-- > 0) {
        sum ^= (uint32_t)*bytes++ << 24;
        for (int i = 0; i < 8; i++)
            sum = sum << 1 ^ (sum >> 31 ? 0x04c11db7 : 0);
    }
    return sum;
}

static const unsigned char *fake_utf8decode(const unsigned char *text,
                                            ucschar_t *letter)
{
    int more = *text >= 0xe0 ? 2 : *text >= 0xc0 ? 1 : 0;

    *letter = more == 2 ? *text & 0x0f : more ? *text & 0x1f : *text;
    for (text++; more > 0; more--)
        *letter = *letter << 6 | (*text++ & 0x3f);
    return text;
}

static unsigned char *fake_utf8encode(unsigned long letter,
                                      unsigned char *text)
{
    if (letter < 0x80)
        *text++ = letter;
    else if (letter < 0x800) {
        *text++ = 0xc0 | letter >> 6;
        *text++ = 0x80 | (letter & 0x3f);
    } else {
        *text++ = 0xe0 | letter >> 12;
        *text++ = 0x80 | (letter >> 6 & 0x3f);
        *text++ = 0x80 | (letter & 0x3f);
    }
    return text;
}

static void nothing(void) { }
static void fake_init(struct mutex *mutex) { mutex->held = 0; }

static void fake_lock(struct mutex *mutex)
{
    assert(mutex->held == 0);
    mutex->held = 1;
}

static void fake_unlock(struct mutex *mutex)
{
    assert(mutex->held == 1);
    mutex->held = 0;
}

static const struct plugin_api api = {
    .memcpy = memcpy, .memset = memset, .qsort = qsort,
    .crc_32 = fake_crc_32,
    .utf8decode = fake_utf8decode, .utf8encode = fake_utf8encode,
    .open = fake_open, .close = fake_close, .read = fake_read,
    .write = fake_write, .lseek = fake_lseek, .remove = fake_remove,
    .card_space = fake_card_space, .yield = nothing,
    .mutex_init = fake_init, .mutex_lock = fake_lock,
    .mutex_unlock = fake_unlock,
};
const struct plugin_api *rb = &api;
