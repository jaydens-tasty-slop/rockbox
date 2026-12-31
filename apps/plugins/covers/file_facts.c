/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "file_facts.h"
#include "dir.h"

static bool find_in_folder(DIR *folder, const char *name,
                           struct file_facts *facts)
{
    struct dirent *entry;

    while ((entry = rb->readdir(folder))) {
        if (rb->strcasecmp(entry->d_name, name))
            continue;
        struct dirinfo info = rb->dir_get_info(folder, entry);
        *facts = (struct file_facts){ .size = info.size,
                                      .changed = info.mtime };
        return true;
    }
    return false;
}

bool file_facts(const char *path, struct file_facts *facts)
{
    static char folder_name[MAX_PATH];
    const char *slash = rb->strrchr(path, '/');

    if (!slash)
        return false;
    /* "/" for a file in the root */
    rb->strlcpy(folder_name, path, MAX(slash - path, 1) + 1);

    DIR *folder = rb->opendir(folder_name);
    if (!folder)
        return false;
    bool found = find_in_folder(folder, slash + 1, facts);
    rb->closedir(folder);
    return found;
}
