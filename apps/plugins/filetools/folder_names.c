/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "folder_names.h"
#include "paths.h"

#define NAMES_SIZE 4096
#define MAX_NAMES  128
/* So many before the one asked for are read too: a list goes both ways */
#define LEAD       16

static char folder[MAX_PATH];
static int count;                       /* in the folder */
static int first, held;                 /* the piece in memory */
static char names[NAMES_SIZE];
static uint16_t starts[MAX_NAMES];      /* of each name in `names` */
static int names_used;

static bool hold_name(const char *name)
{
    int size = rb->strlen(name) + 1;

    if (held == MAX_NAMES || names_used + size > NAMES_SIZE)
        return false;
    rb->memcpy(names + names_used, name, size);
    starts[held++] = names_used;
    names_used += size;
    return true;
}

static int compare_names(const void *a, const void *b)
{
    return rb->strcasecmp(names + *(const uint16_t *)a,
                          names + *(const uint16_t *)b);
}

static bool is_shown_folder(DIR *dir, struct dirent *entry)
{
    struct dirinfo info = rb->dir_get_info(dir, entry);

    if (!(info.attribute & ATTR_DIRECTORY) ||
        path_is_special(entry->d_name, info.attribute))
        return false;
    return entry->d_name[0] != '.' ||
           rb->global_settings->dirfilter == SHOW_ALL;
}

/* Hold the names from `from` on, as many as fit, and count them all */
static bool read_folder(const char *path, int from)
{
    DIR *dir = rb->opendir(path);
    struct dirent *entry;
    bool full = false;

    if (!dir)
        return false;
    first = from;
    count = held = names_used = 0;
    while ((entry = rb->readdir(dir))) {
        if (is_shown_folder(dir, entry)) {
            if (count >= from && !full)
                full = !hold_name(entry->d_name);
            count++;
        }
        rb->yield();
    }
    rb->closedir(dir);
    if (held == count)
        rb->qsort(starts, held, sizeof(starts[0]), compare_names);
    return true;
}

bool folder_names_open(const char *path)
{
    if (!read_folder(path, 0))
        return false;
    rb->strlcpy(folder, path, sizeof(folder));
    return true;
}

int folder_names_count(void)
{
    return count;
}

const char *folder_names_get(int index)
{
    if (index < first || index >= first + held) {
        int counted = count;

        read_folder(folder, MAX(index - LEAD, 0));
        count = counted;                /* the list's length stays */
    }
    return index >= first && index < first + held
           ? names + starts[index - first] : "";
}
