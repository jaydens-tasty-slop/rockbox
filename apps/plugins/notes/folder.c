/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "folder.h"
#include "card.h"
#include "note.h"
#include "pins.h"
#include "lib/ui/ui_path.h"

/* More than are in view at once, or they would push each other out */
#define SUMMARIES 14
#define MOST_LEFTOVERS 8

struct folder_note {
    uint32_t time;
    uint16_t name;              /* where it is in the memory */
    bool is_pinned;
};

/* The names grow from the front of the memory, the entries from its end */
static const char *folder;
static char *names;
static struct folder_note *entries;
static int count;

struct kept_summary { int index; struct summary summary; };
static struct kept_summary *summaries;  /* before the names */
static int next_summary;

/* ---- reading the folder ---- */

static bool is_note(const char *name)
{
    static const char *const endings[] = { ".txt", ".md", ".shopper" };
    const char *dot = rb->strrchr(name, '.');

    if (name[0] == '.' || !dot)
        return false;
    for (unsigned i = 0; i < ARRAYLEN(endings); i++)
        if (!rb->strcasecmp(dot, endings[i]))
            return true;
    return false;
}

/* A write that was cut off left a file: cuts its name down to the note's.
 * Another program's file could end so too. */
static bool is_unfinished_note(char *name)
{
    int length = rb->strlen(name) - rb->strlen(UI_FILE_UNFINISHED);

    if (length <= 0 || rb->strcmp(name + length, UI_FILE_UNFINISHED))
        return false;
    name[length] = '\0';
    return is_note(name);
}

/* One at a time, as the folder can't be changed while it is read */
static bool recover_one(void)
{
    DIR *directory = rb->opendir(folder);
    struct dirent *entry;
    char path[MAX_PATH];
    bool found = false;

    while (directory && !found && (entry = rb->readdir(directory))) {
        if (!is_unfinished_note(entry->d_name))
            continue;
        rb->snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
        found = true;
    }
    if (directory)
        rb->closedir(directory);
    return found && ui_file_recover(path);
}

static int by_place_in_list(const void *a, const void *b)
{
    const struct folder_note *first = a, *second = b;

    if (first->is_pinned != second->is_pinned)
        return first->is_pinned ? -1 : 1;
    if (first->time != second->time)
        return first->time > second->time ? -1 : 1;
    return rb->strcasecmp(names + first->name, names + second->name);
}

static void mark_pinned(const char *name)
{
    for (int i = 0; i < count; i++)
        if (!rb->strcasecmp(folder_name(i), name))
            entries[i].is_pinned = true;
}

/* false: it doesn't fit */
static bool add_entry(const char *name, uint32_t time, int *names_size)
{
    int length = rb->strlen(name) + 1;

    if (names + *names_size + length > (char *)(entries - 1) ||
        *names_size > UINT16_MAX - length)
        return false;
    *--entries = (struct folder_note){ .time = time, .name = *names_size };
    memcpy(names + *names_size, name, length);
    *names_size += length;
    count++;
    return true;
}

static bool read_entries(void)
{
    DIR *directory = rb->opendir(folder);
    struct dirent *entry;
    int names_size = 0;
    bool all_fit = true;

    while (directory && (entry = rb->readdir(directory))) {
        struct dirinfo info = rb->dir_get_info(directory, entry);
        if (!(info.attribute & ATTR_DIRECTORY) && is_note(entry->d_name))
            all_fit &= add_entry(entry->d_name, info.mtime, &names_size);
    }
    if (directory)
        rb->closedir(directory);
    return all_fit;
}

bool folder_read(const char *path, char *memory, size_t size)
{
    bool all_fit;

    folder = path;
    summaries = (struct kept_summary *)memory;
    names = (char *)(summaries + SUMMARIES);
    entries = (struct folder_note *)(memory + size / sizeof(*entries) *
                               sizeof(*entries));
    count = 0;
    for (int i = 0; i < SUMMARIES; i++)
        summaries[i].index = -1;
    for (int i = 0; i < MOST_LEFTOVERS && recover_one(); i++)
        ;
    all_fit = read_entries();
    pins_for_each(mark_pinned);
    rb->qsort(entries, count, sizeof(*entries), by_place_in_list);
    return all_fit;
}

/* ---- the notes ---- */

int folder_count(void)
{
    return count;
}

const char *folder_name(int index)
{
    return names + entries[index].name;
}

bool folder_is_pinned(int index)
{
    return entries[index].is_pinned;
}

void folder_path(int index, char path[MAX_PATH])
{
    rb->snprintf(path, MAX_PATH, "%s/%s", folder, folder_name(index));
}

int folder_find(const char *path)
{
    const char *slash = rb->strrchr(path, '/');

    for (int i = 0; slash && i < count; i++)
        if (!rb->strcasecmp(folder_name(i), slash + 1))
            return i;
    return -1;
}

const struct summary *folder_summary(int index)
{
    for (int i = 0; i < SUMMARIES; i++)
        if (summaries[i].index == index)
            return &summaries[i].summary;
    return NULL;
}

void folder_summarize(int index)
{
    char path[MAX_PATH];

    if (index < 0 || index >= count || folder_summary(index))
        return;
    folder_path(index, path);
    summary_read(&summaries[next_summary].summary, path);
    summaries[next_summary].index = index;
    next_summary = (next_summary + 1) % SUMMARIES;
}
