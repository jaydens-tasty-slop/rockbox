/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pins.h"
#include "lib/ui/ui_files.h"

#define PINS_FILE PLUGIN_APPS_DATA_DIR "/notes.pins"

void pins_recover(void)
{
    ui_file_recover(PINS_FILE);
}

bool pins_for_each(void (*use)(const char *name))
{
    int file = rb->open(PINS_FILE, O_RDONLY), length;
    char name[MAX_PATH];

    if (file < 0)
        return ui_file_is_missing(PINS_FILE);
    while ((length = rb->read_line(file, name, sizeof(name))) > 0)
        if (name[0])
            use(name);
    rb->close(file);
    return length == 0;
}

static const char *looked_for;
static bool is_found;

static void compare(const char *name)
{
    is_found |= !rb->strcasecmp(name, looked_for);
}

/* false: not all could be read */
static bool look_for(const char *name)
{
    looked_for = name;
    is_found = false;
    return pins_for_each(compare);
}

bool pins_has(const char *name)
{
    look_for(name);
    return is_found;
}

static void write_name(const char *name)
{
    ui_file_write(name, rb->strlen(name));
    ui_file_write("\n", 1);
}

static void copy_others(const char *name)
{
    if (rb->strcasecmp(name, looked_for))
        write_name(name);
}

bool pins_set(const char *name, bool is_pinned)
{
    bool is_read;

    /* the last save may have failed halfway */
    if (!ui_file_recover(PINS_FILE) || !look_for(name))
        return false;
    if (is_found == is_pinned)
        return true;
    if (!ui_file_begin(PINS_FILE))
        return false;
    is_read = pins_for_each(copy_others);
    if (is_pinned)
        write_name(name);
    return ui_file_finish(is_read) == UI_FILE_SAVED;
}
