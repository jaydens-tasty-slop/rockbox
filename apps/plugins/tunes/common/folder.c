/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "folder.h"

#define MAX_FILES   400         /* the rest of a larger folder isn't seen */
#define NAMES_SIZE  (8 * 1024)

static char folder[MAX_PATH];   /* with its '/' at the end */
static char names[NAMES_SIZE];
static size_t names_used;
static const char *files[MAX_FILES];
static int file_count;

/* Playing order: order[i] is an index into files[] */
static short order[MAX_FILES];
static int place;               /* of the present file in it */

static bool is_song(const char *name, const char *const *extensions)
{
    const char *extension = rb->strrchr(name, '.');

    /* "._name.mid" is what a Mac leaves beside the file */
    if (!extension || name[0] == '.')
        return false;
    for (; *extensions; extensions++)
        if (!rb->strcasecmp(extension + 1, *extensions))
            return true;
    return false;
}

static void add_file(const char *name)
{
    size_t size = rb->strlen(name) + 1;

    if (file_count == MAX_FILES || names_used + size > NAMES_SIZE)
        return;
    memcpy(names + names_used, name, size);
    files[file_count++] = names + names_used;
    names_used += size;
}

static void read_names(const char *const *extensions)
{
    DIR *directory = rb->opendir(folder);
    struct dirent *entry;

    if (!directory)
        return;
    while ((entry = rb->readdir(directory))) {
        const char *name = (const char *)entry->d_name;
        struct dirinfo info = rb->dir_get_info(directory, entry);

        if (!(info.attribute & ATTR_DIRECTORY) && is_song(name, extensions))
            add_file(name);
    }
    rb->closedir(directory);
}

static int compare_names(const void *a, const void *b)
{
    return rb->strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

/* The opened file was read twice */
static void drop_doubles(void)
{
    int kept = 1;

    for (int i = 1; i < file_count; i++)
        if (rb->strcmp(files[i], files[kept - 1]))
            files[kept++] = files[i];
    file_count = kept;
}

static int find_file(const char *name)
{
    for (int i = 0; i < file_count; i++)
        if (!rb->strcmp(files[i], name))
            return i;
    return -1;
}

void folder_read(const char *path, const char *const *extensions)
{
    const char *name;

    rb->strlcpy(folder, path, sizeof(folder));
    char *slash = rb->strrchr(folder, '/');
    if (slash)
        slash[1] = '\0';
    else
        folder[0] = '\0';
    name = path + rb->strlen(folder);

    file_count = 0;
    names_used = 0;
    add_file(name);             /* it counts whatever it is called */
    read_names(extensions);
    rb->qsort(files, file_count, sizeof(files[0]), compare_names);
    drop_doubles();
    folder_shuffle(false);
    folder_choose(MAX(find_file(name), 0));
}

int folder_count(void)
{
    return file_count;
}

const char *folder_name(int index)
{
    return files[index];
}

int folder_present(void)
{
    return order[place];
}

void folder_choose(int index)
{
    for (int i = 0; i < file_count; i++)
        if (order[i] == index)
            place = i;
}

const char *folder_path(void)
{
    static char path[MAX_PATH];

    if (!file_count)
        return "";
    rb->snprintf(path, sizeof(path), "%s%s", folder, files[order[place]]);
    return path;
}

bool folder_step(int by)
{
    int next = place + by;
    bool went_around = next < 0 || next >= file_count;

    if (file_count)
        place = (next + file_count) % file_count;
    return !went_around;
}

static void swap_places(int a, int b)
{
    short kept = order[a];

    order[a] = order[b];
    order[b] = kept;
}

void folder_shuffle(bool shuffled)
{
    int present = file_count && place < file_count ? order[place] : 0;

    for (int i = 0; i < file_count; i++)
        order[i] = i;
    place = present;
    if (!shuffled)
        return;
    rb->srand(*rb->current_tick);
    for (int i = file_count - 1; i > 0; i--)
        swap_places(i, rb->rand() % (i + 1));
    folder_choose(present);
    swap_places(0, place);
    place = 0;
}
