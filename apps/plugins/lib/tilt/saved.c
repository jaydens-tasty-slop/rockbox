/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"
#include "lib/ui/ui_saved.h"

#define MAGIC    0x544c5431
#define MAX_SIZE 1024
#define FILES    2                      /* the app's, and the settings */

struct file_header { uint32_t magic, version, size, checksum; };

static struct app_file {
    char path[MAX_PATH];
    struct file_header header;
    struct ui_saved saved;
} files[FILES];

static struct file_header header_for(unsigned version, const void *data,
                                     size_t size)
{
    return (struct file_header){
        .magic = MAGIC, .version = version, .size = size,
        .checksum = rb->crc_32(data, size, 0xffffffff),
    };
}

/* The one of this name, or a free one for it */
static struct app_file *find_file(const char *name)
{
    char path[MAX_PATH];
    int i = 0;

    rb->snprintf(path, sizeof(path), PLUGIN_APPS_DATA_DIR "/%s", name);
    while (i < FILES - 1 && files[i].path[0] &&
           rb->strcmp(files[i].path, path))
        i++;
    rb->strlcpy(files[i].path, path, sizeof(files[i].path));
    files[i].saved.path = files[i].path;
    files[i].saved.parts[0].data = &files[i].header;
    files[i].saved.parts[0].size = sizeof(files[i].header);
    return &files[i];
}

static void set_data(struct app_file *file, void *data, size_t size)
{
    file->saved.parts[1].data = data;
    file->saved.parts[1].size = size;
}

bool saved_read(const char *name, unsigned version, void *data, size_t size)
{
    static uint8_t loaded[MAX_SIZE];
    struct app_file *file = find_file(name);
    struct file_header expected;

    if (size > sizeof(loaded))
        return false;
    set_data(file, loaded, size);
    if (!ui_saved_load(&file->saved))
        return false;
    expected = header_for(version, loaded, size);
    if (memcmp(&file->header, &expected, sizeof(expected)))
        return false;
    memcpy(data, loaded, size);
    return true;
}

bool saved_write(const char *name, unsigned version, void *data, size_t size)
{
    struct app_file *file = find_file(name);

    file->header = header_for(version, data, size);
    set_data(file, data, size);
    return ui_saved_store(&file->saved) == UI_FILE_SAVED;
}
