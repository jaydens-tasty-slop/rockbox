/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <sys/stat.h>
#include "support.h"

static char card[200];
long bytes_until_full = -1;
long actions_until_stop = -1;
long actions_done;
bool writes_go_bad;
bool reads_fail;
bool folder_has_fault;
struct tm test_time;
long test_tick;

const char *on_card(const char *path)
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
}

void empty_card(void)
{
    char path[300];
    DIR *directory = opendir(on_card("/data"));

    for (struct dirent *entry; (entry = readdir(directory));) {
        snprintf(path, sizeof(path), "/data/%s", entry->d_name);
        if (entry->d_name[0] != '.')
            unlink(on_card(path));
    }
    closedir(directory);
}

/* ---- the card, which can fill up or stop ---- */

enum luck { WORKS, CUT, FAILS };

static enum luck next_action(void)
{
    actions_done++;
    if (actions_until_stop < 0)
        return WORKS;
    if (actions_until_stop == 0)
        return FAILS;
    return --actions_until_stop == 0 ? CUT : WORKS;
}

static off_t card_filesize(int file)
{
    struct stat status;

    return fstat(file, &status) ? -1 : status.st_size;
}

static int card_open(const char *path, int flags, ...)
{
    return next_action() != WORKS ? -1 : open(on_card(path), flags, 0666);
}

static ssize_t card_read(int file, void *data, size_t size)
{
    return next_action() != WORKS || reads_fail ? -1 : read(file, data, size);
}

static ssize_t card_write(int file, const void *data, size_t size)
{
    enum luck luck = next_action();

    if (luck == FAILS)
        return -1;
    if (luck == CUT)
        size /= 2;
    if (bytes_until_full >= 0) {        /* only what is added needs room */
        off_t end = lseek(file, 0, SEEK_CUR) + size;
        long added = MAX(end - card_filesize(file), 0);
        long missing = MAX(MIN(added, (long)size) - bytes_until_full, 0);
        size -= missing;
        bytes_until_full -= MIN(added, (long)size);
    }
    ssize_t written = write(file, data, size);
    if (writes_go_bad && written > 0)
        pwrite(file, "\xff", 1, lseek(file, 0, SEEK_CUR) - 1);
    return luck == CUT ? -1 : written;
}

static int card_close(int file)
{
    int result = close(file);

    return next_action() != WORKS ? -1 : result;
}

static int card_ftruncate(int file, off_t size)
{
    return next_action() != WORKS ? -1 : ftruncate(file, size);
}

static int card_remove(const char *path)
{
    return next_action() != WORKS ? -1 : unlink(on_card(path));
}

static int card_rename(const char *from, const char *to)
{
    return next_action() != WORKS ? -1 : rename(on_card(from), on_card(to));
}

static bool card_file_exists(const char *path)
{
    if (access(on_card(path), F_OK) == 0)
        return true;
    if (folder_has_fault)
        errno = EIO;
    return false;
}

/* As the core's */
static int card_read_line(int file, char *line, int size)
{
    int count = 0, used = 0;
    char c;

    while (count < size - 1) {
        ssize_t length = card_read(file, &c, 1);
        if (length < 0)
            return -1;
        if (length == 0)
            break;
        used++;
        if (c == '\n')
            break;
        if (c != '\r')
            line[count++] = c;
    }
    line[count] = '\0';
    return used;
}

static uint32_t crc_32(const void *data, uint32_t size, uint32_t crc)
{
    const uint8_t *bytes = data;

    while (size--) {
        crc ^= (uint32_t)*bytes++ << 24;
        for (int i = 0; i < 8; i++)
            crc = crc << 1 ^ (crc >> 31 ? 0x04c11db7 : 0);
    }
    return crc;
}

/* ---- files as the test sees them ---- */

void write_card_file(const char *path, const void *data, size_t size)
{
    FILE *file = fopen(on_card(path), "wb");

    fwrite(data, 1, size, file);
    fclose(file);
}

long read_card_file(const char *path, void *data, size_t size)
{
    FILE *file = fopen(on_card(path), "rb");

    if (!file)
        return -1;
    size = fread(data, 1, size, file);
    fclose(file);
    return size;
}

/* ---- the rest ---- */

static struct tm *card_time(void) { return &test_time; }

static int card_set_time(const struct tm *time)
{
    test_time = *time;
    return 0;
}

/* As on players with little memory: their snprintf() has no long long */
static int card_snprintf(char *to, size_t size, const char *format, ...)
{
    va_list arguments;
    int length;

    if (strstr(format, "%ll"))
        abort();
    va_start(arguments, format);
    length = vsnprintf(to, size, format, arguments);
    va_end(arguments);
    return length;
}

static const struct test_api api = {
    .open = card_open, .read = card_read, .write = card_write,
    .lseek = lseek, .ffilesize = card_filesize,
    .ftruncate = card_ftruncate, .close = card_close, .remove = card_remove,
    .rename = card_rename,
    .file_exists = card_file_exists, .read_line = card_read_line,
    .crc_32 = crc_32, .snprintf = card_snprintf, .strlcpy = strlcpy,
    .strlen = strlen, .strcmp = strcmp, .strncmp = strncmp,
    .strcasecmp = strcasecmp, .strncasecmp = strncasecmp,
    .strrchr = (char *(*)(const char *, int))strrchr,
    .strchr = (char *(*)(const char *, int))strchr, .memcmp = memcmp,
    .atoi = atoi, .get_time = card_time, .mktime = mktime,
    .gmtime_r = gmtime_r, .set_time = card_set_time,
    .current_tick = &test_tick,
};
const struct test_api *rb = &api;
