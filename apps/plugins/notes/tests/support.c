/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include "support.h"

static char card[100];
long bytes_until_full = -1;
int calls_until_failure = -1, failing_calls;
bool folder_has_fault;

static const char *on_card(const char *path)
{
    static char paths[2][600];
    static int next;
    char *full = paths[next++ % 2];

    snprintf(full, sizeof(paths[0]), "%s%s", card, path);
    return full;
}

void set_card(void)
{
    snprintf(card, sizeof(card), "/dev/shm/notes-test-%d", (int)getpid());
    mkdir(card, 0777);
    mkdir(on_card("/Notes"), 0777);
}

/* ---- failures ---- */

static bool fails(void)
{
    if (calls_until_failure < 0)
        return false;
    if (calls_until_failure > 0) {
        calls_until_failure--;
        return false;
    }
    if (failing_calls == 0)
        return false;
    failing_calls--;
    errno = EIO;
    return true;
}

static off_t card_filesize(int file)
{
    struct stat status;

    return fstat(file, &status) ? -1 : status.st_size;
}

static int card_open(const char *path, int flags, ...)
{
    return fails() ? -1 : open(on_card(path), flags, 0666);
}

static ssize_t card_read(int file, void *data, size_t size)
{
    return fails() ? -1 : read(file, data, size);
}

/* A write that fails has written a part */
static ssize_t card_write_bytes(int file, const void *data, size_t size)
{
    if (fails()) {
        size_t part = size / 2;
        return write(file, data, part) == (ssize_t)part ? -1 : -1;
    }
    if (bytes_until_full >= 0) {        /* only what is added needs room */
        off_t end = lseek(file, 0, SEEK_CUR) + size;
        long added = MAX(end - card_filesize(file), 0);
        long missing = MAX(MIN(added, (long)size) - bytes_until_full, 0);
        size -= missing;
        bytes_until_full -= MIN(added, (long)size);
    }
    return write(file, data, size);
}

static int card_ftruncate(int file, off_t size)
{
    return fails() ? -1 : ftruncate(file, size);
}

static int card_close(int file)
{
    bool failed = fails();

    close(file);
    return failed ? -1 : 0;
}

static int card_rename(const char *from, const char *to)
{
    return fails() ? -1 : rename(on_card(from), on_card(to));
}

static int card_remove(const char *path)
{
    return fails() ? -1 : unlink(on_card(path));
}

static int card_mkdir(const char *path)
{
    return fails() ? -1 : mkdir(on_card(path), 0777);
}

static bool card_exists(const char *path)
{
    if (access(on_card(path), F_OK) == 0)
        return true;
    if (folder_has_fault)
        errno = EIO;
    return false;
}

/* ---- the rest of the player ---- */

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

/* Latin-1, and for the player's code page (-1) one of three-byte growth, the
 * most there is */
static unsigned char *iso_decode(const unsigned char *from, unsigned char *to,
                                 int codepage, int count)
{
    while (count-- > 0) {
        unsigned char c = *from++;
        if (c < 0x80)
            *to++ = c;
        else if (codepage < 0) {
            *to++ = 0xe2;
            *to++ = 0x80 | (c >> 6 & 0x3f);
            *to++ = 0x80 | (c & 0x3f);
        } else {
            *to++ = 0xc0 | c >> 6;
            *to++ = 0x80 | (c & 0x3f);
        }
    }
    return to;
}

static const unsigned char *utf8decode(const unsigned char *text,
                                       ucschar_t *code)
{
    int more = *text >= 0xf0 ? 3 : *text >= 0xe0 ? 2 : *text >= 0xc0 ? 1 : 0;

    *code = *text++;
    while (more-- > 0 && (*text & 0xc0) == 0x80)
        *code = *code << 6 | (*text++ & 0x3f);
    return text;
}

static struct font *font_get(int font)
{
    static struct font the_font;

    (void)font;
    return &the_font;
}

static int font_get_width(struct font *font, ucschar_t code)
{
    (void)font;
    return 4 + code % 5;
}

/* ---- for the tests ---- */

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
    size = fread(data, 1, size, file);
    fclose(file);
    return size;
}

void remove_card_file(const char *path)
{
    unlink(on_card(path));
}

static int for_each_file(const char *folder, bool removes)
{
    DIR *directory = opendir(on_card(folder));
    struct dirent *entry;
    char path[400];
    int count = 0;

    while (directory && (entry = readdir(directory))) {
        if (entry->d_type != DT_REG)
            continue;
        count++;
        snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
        if (removes)
            remove_card_file(path);
    }
    if (directory)
        closedir(directory);
    return count;
}

void empty_card_folder(const char *folder)
{
    for_each_file(folder, true);
}

int count_card_files(const char *folder)
{
    return for_each_file(folder, false);
}

static const struct test_api api = {
    .open = card_open, .read = card_read, .write = card_write_bytes,
    .lseek = lseek, .ffilesize = card_filesize,
    .ftruncate = card_ftruncate, .close = card_close,
    .rename = card_rename, .remove = card_remove, .mkdir = card_mkdir,
    .file_exists = card_exists, .dir_exists = card_exists,
    .snprintf = snprintf, .strlcpy = strlcpy, .strlcat = strlcat,
    .strcpy = strcpy, .strlen = strlen, .strcmp = strcmp,
    .strcasecmp = strcasecmp, .strchr = strchr, .strrchr = strrchr,
    .memcmp = memcmp, .crc_32 = crc_32, .iso_decode = iso_decode,
    .utf8decode = utf8decode, .font_get = font_get,
    .font_get_width = font_get_width,
};
const struct test_api *rb = &api;
