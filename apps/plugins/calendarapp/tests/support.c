/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <sys/stat.h>
#include "support.h"

static char card[200];
long bytes_until_full = -1;
struct tm test_time = { .tm_year = 126, .tm_mon = 11, .tm_mday = 22,
                        .tm_hour = 9 };
static long tick;

static const char *on_card(const char *path)
{
    static char paths[2][600];
    static int next;
    char *full = paths[next++ % 2];

    snprintf(full, sizeof(paths[0]), "%s%s", card, path);
    return full;
}

void set_card(const char *directory)
{
    snprintf(card, sizeof(card), "%s", directory);
    mkdir(directory, 0777);
    mkdir(on_card("/data"), 0777);
    mkdir(on_card("/Calendar"), 0777);
}

static off_t card_filesize(int file)
{
    struct stat status;

    return fstat(file, &status) ? -1 : status.st_size;
}

static int card_open(const char *path, int flags, ...)
{
    return open(on_card(path), flags, 0666);
}

static ssize_t card_write(int file, const void *data, size_t size)
{
    if (bytes_until_full >= 0) {        /* only what is added needs room */
        off_t end = lseek(file, 0, SEEK_CUR) + size;
        long added = MAX(end - card_filesize(file), 0);
        long missing = MAX(MIN(added, (long)size) - bytes_until_full, 0);
        size -= missing;
        bytes_until_full -= MIN(added, (long)size);
    }
    return write(file, data, size);
}

static int card_rename(const char *from, const char *to)
{
    return rename(on_card(from), on_card(to));
}

static int card_remove(const char *path)
{
    return unlink(on_card(path));
}

static bool card_file_exists(const char *path)
{
    return access(on_card(path), F_OK) == 0;
}

static DIR *card_opendir(const char *path)
{
    return opendir(on_card(path));
}

static struct tm *card_time(void)
{
    return &test_time;
}

void write_card_file(const char *path, const void *data, size_t size)
{
    FILE *file = fopen(on_card(path), "wb");

    fwrite(data, 1, size, file);
    fclose(file);
}

long read_card_file(const char *path, char *data, size_t size)
{
    FILE *file = fopen(on_card(path), "rb");

    if (!file)
        return -1;
    size = fread(data, 1, size - 1, file);
    data[size] = '\0';
    fclose(file);
    return size;
}

void remove_card_file(const char *path)
{
    unlink(on_card(path));
}

static uint32_t crc_32(const void *data, uint32_t size, uint32_t crc)
{
    const uint8_t *bytes = data;

    for (uint32_t i = 0; i < size; i++) {
        crc ^= (uint32_t)bytes[i] << 24;
        for (int bit = 0; bit < 8; bit++)
            crc = crc << 1 ^ (crc >> 31 ? 0x04c11db7 : 0);
    }
    return crc;
}

static const struct test_api api = {
    .open = card_open, .read = read, .write = card_write, .lseek = lseek,
    .ftruncate = ftruncate, .memcmp = memcmp, .crc_32 = crc_32,
    .ffilesize = card_filesize, .close = close, .rename = card_rename,
    .remove = card_remove, .file_exists = card_file_exists,
    .opendir = card_opendir, .readdir = readdir, .closedir = closedir,
    .snprintf = snprintf, .strlcpy = strlcpy, .strlcat = strlcat,
    .strcpy = strcpy, .strlen = strlen, .strcmp = strcmp,
    .strcasecmp = strcasecmp, .strncasecmp = strncasecmp, .rand = rand,
    .get_time = card_time, .current_tick = &tick,
};
const struct test_api *rb = &api;
