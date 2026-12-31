/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "folder.h"
#include "lib/ui/ui_path.h"

static struct
{
    char path[MAX_PATH];
    int index;                          /* in the browser's list; -1: alone */
    int number, count;
} folder;

static bool is_picture_name(const char *name)
{
    static const char *const endings[] = {
        ".bmp", ".jpg", ".jpe", ".jpeg", ".png", ".ppm", ".gif" };
    const char *ending = rb->strrchr(name, '.');

    for (int i = 0; ending && i < (int)ARRAYLEN(endings); i++)
        if (!rb->strcasecmp(ending, endings[i]))
            return true;
    return false;
}

/* The browser's entry, or NULL if it is no picture. Its name can move in
 * memory, so it is asked for again each time and never kept. */
static const char *picture_at(int index)
{
    struct tree_context *tree = rb->tree_get_context();
    struct entry *entry = rb->tree_get_entries(tree) + index;

    if (entry->attr & ATTR_DIRECTORY || !is_picture_name(entry->name))
        return NULL;
    return entry->name;
}

/* None if the browser shows the database: its entries are something else. */
static int browser_entries(void)
{
    struct tree_context *tree = rb->tree_get_context();
    return *tree->dirfilter == SHOW_ID3DB ? 0 : tree->filesindir;
}

const char *folder_path(void) { return folder.path; }
int folder_count(void) { return folder.count; }
int folder_number(void) { return folder.number; }

const char *folder_name(void)
{
    return path_name(folder.path);
}

static void find_place(void)
{
    folder.count = folder.number = 0;
    for (int i = 0; i < browser_entries(); i++)
    {
        const char *name = picture_at(i);
        if (!name)
            continue;
        folder.count++;
        if (folder.index < 0 && !rb->strcmp(name, folder_name()))
        {
            folder.index = i;
            folder.number = folder.count;
        }
    }
}

void folder_open_alone(const char *path)
{
    rb->strlcpy(folder.path, path, sizeof(folder.path));
    folder.index = -1;
    folder.count = folder.number = 1;
}

void folder_open(const char *path)
{
    folder_open_alone(path);
    find_place();
    if (folder.index < 0)
        folder.count = folder.number = 1;
}

bool folder_move(int direction)
{
    int entries = browser_entries(), index = folder.index;
    const char *name;

    if (folder.count < 2 || folder.index >= entries)
        return false;
    do
        index = (index + direction + entries) % entries;
    while (!(name = picture_at(index)) && index != folder.index);
    if (!name)
        return false;

    int start = folder_name() - folder.path;
    rb->strlcpy(folder.path + start, name, sizeof(folder.path) - start);
    folder.index = index;
    folder.number = (folder.number - 1 + direction + folder.count) % folder.count + 1;
    return true;
}
