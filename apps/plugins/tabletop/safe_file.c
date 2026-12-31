/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "safe_file.h"
#include "lib/ui/ui_files.h"

struct file_header { uint32_t version, size, checksum; };

static bool is_unread;

bool safe_file_is_unread(void)
{
    return is_unread;
}

static struct file_header header_for(uint32_t version, const void *data,
                                     size_t size)
{
    return (struct file_header){
        .version = version, .size = size,
        .checksum = rb->crc_32(data, size, 0xffffffff),
    };
}

static bool is_same(const struct file_header *a, const struct file_header *b)
{
    return !rb->memcmp(a, b, sizeof(*a));
}

static void file_path(char path[MAX_PATH], const char *name)
{
    rb->snprintf(path, MAX_PATH, PLUGIN_APPS_DATA_DIR "/%s", name);
}

enum reading { READ_WHOLE, READ_TOO_SHORT, READ_MISSING, READ_FAILED };

static enum reading read_part(int file, void *data, size_t size)
{
    ssize_t length = rb->read(file, data, size);

    return length < 0 ? READ_FAILED
         : length < (ssize_t)size ? READ_TOO_SHORT : READ_WHOLE;
}

/* The file's header, and its data into `data` unless that is NULL */
static enum reading read_file(const char *path, struct file_header *header,
                              void *data, size_t size)
{
    int file = rb->open(path, O_RDONLY);
    enum reading reading;

    if (file < 0)
        return ui_file_is_missing(path) ? READ_MISSING : READ_FAILED;
    reading = read_part(file, header, sizeof(*header));
    if (reading == READ_WHOLE && data)
        reading = read_part(file, data, size);
    rb->close(file);
    return reading;
}

bool safe_file_read(const char *name, uint32_t version, void *data,
                    size_t size)
{
    struct file_header header, expected;
    enum reading reading = READ_FAILED;
    char path[MAX_PATH];

    file_path(path, name);
    if (ui_file_recover(path))
        reading = read_file(path, &header, data, size);
    is_unread = reading == READ_FAILED;
    if (reading != READ_WHOLE)
        return false;
    expected = header_for(version, data, size);
    return is_same(&header, &expected);
}

bool safe_file_write(const char *name, uint32_t version, const void *data,
                     size_t size)
{
    struct file_header header = header_for(version, data, size), old;
    char path[MAX_PATH];

    file_path(path, name);
    /* first: half saved, a file has its new header already */
    if (is_unread || !ui_file_recover(path))
        return false;
    if (read_file(path, &old, NULL, 0) == READ_WHOLE && is_same(&old, &header))
        return true;
    if (!ui_file_begin(path))
        return false;
    ui_file_write(&header, sizeof(header));
    ui_file_write(data, size);
    return ui_file_finish(true) == UI_FILE_SAVED;
}
