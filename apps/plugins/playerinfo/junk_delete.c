/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "junk_delete.h"
#include "lib/folder_walk.h"

/* Files deleted in one step, before the caller gets a turn */
#define FILES_PER_STEP 8

/* The part of a path up to the next '/' is `name` */
static bool part_is(const char *part, int length, const char *name)
{
    return length == (int)rb->strlen(name) &&
           rb->strncasecmp(part, name, length) == 0;
}

bool junk_path_is_safe(const char *path)
{
    int length = rb->strlen(path);

    if (path[0] != '/' || length < 2 || length >= MAX_PATH)
        return false;
    if (rb->strcasecmp(path, ROCKBOX_DIR) == 0)
        return false;

    for (const char *part = path + 1; ; ) {
        const char *slash = rb->strchr(part, '/');
        int part_length = slash ? slash - part : (int)rb->strlen(part);

        if (part_length == 0 || part_is(part, part_length, ".") ||
            part_is(part, part_length, ".."))
            return false;
        if (!slash)
            return true;
        part = slash + 1;
    }
}

void junk_delete_start(struct junk_delete *delete, const char *path,
                       bool is_folder, uint64_t bytes)
{
    rb->memset(delete, 0, sizeof(*delete));
    delete->failed = !junk_path_is_safe(path);
    if (delete->failed)
        return;
    rb->strlcpy(delete->path, path, sizeof(delete->path));
    delete->item_length = rb->strlen(delete->path);
    delete->is_folder = is_folder;
    delete->file_bytes = bytes;
}

/* Back to the folder that holds the one at path */
static void go_up(struct junk_delete *delete)
{
    *rb->strrchr(delete->path, '/') = '\0';
}

static bool fail(struct junk_delete *delete)
{
    delete->failed = true;
    return false;
}

/* rb->remove() takes files and links, not folders. So it is tried on what
 * looks like a folder too: a link to one goes here and is never entered. */
static bool delete_file_or_link(struct junk_delete *delete, bool is_folder,
                                uint64_t bytes)
{
    if (rb->remove(delete->path) != 0)
        return false;
    if (is_folder)
        delete->folders++;
    else {
        delete->files++;
        delete->bytes += bytes;
    }
    return true;
}

enum pass_result {
    PASS_EMPTY,                 /* nothing is left in the folder */
    PASS_MORE,                  /* look again */
    PASS_WENT_DOWN,             /* path is now a folder inside it */
    PASS_FAILED,
};

/* One entry of the folder at path */
static enum pass_result delete_entry(struct junk_delete *delete,
                                     const char *name, struct dirinfo info)
{
    bool is_folder = info.attribute & ATTR_DIRECTORY;

    if (info.attribute & ATTR_VOLUME)
        return PASS_FAILED;             /* another card inside it: hands off */
    if (!path_add(delete->path, name))
        return PASS_FAILED;
    if (delete_file_or_link(delete, is_folder, (uint32_t)info.size)) {
        go_up(delete);
        return PASS_MORE;
    }
    return is_folder ? PASS_WENT_DOWN : PASS_FAILED;
}

/* Delete the first few files in the folder at path, or go into its first
 * folder */
static enum pass_result delete_in_folder(struct junk_delete *delete)
{
    enum pass_result result = PASS_EMPTY;
    struct dirent *entry;
    DIR *dir = rb->opendir(delete->path);
    int count = 0;

    if (!dir)
        return PASS_FAILED;
    while (count < FILES_PER_STEP && result <= PASS_MORE &&
           (entry = rb->readdir(dir))) {
        if (rb->strcmp(entry->d_name, ".") == 0 ||
            rb->strcmp(entry->d_name, "..") == 0)
            continue;
        result = delete_entry(delete, entry->d_name,
                              rb->dir_get_info(dir, entry));
        count++;
    }
    rb->closedir(dir);
    return result;
}

/* The folder at path is empty: delete it. Returns whether there is more. */
static bool delete_empty_folder(struct junk_delete *delete)
{
    if (rb->rmdir(delete->path) != 0)
        return fail(delete);
    delete->folders++;
    if ((int)rb->strlen(delete->path) <= delete->item_length)
        return false;
    go_up(delete);
    return true;
}

bool junk_delete_step(struct junk_delete *delete)
{
    bool at_item = (int)rb->strlen(delete->path) == delete->item_length;

    if (delete->failed)
        return false;
    if (at_item && delete_file_or_link(delete, delete->is_folder,
                                       delete->file_bytes))
        return false;
    if (!delete->is_folder)
        return fail(delete);

    switch (delete_in_folder(delete)) {
    case PASS_EMPTY:
        return delete_empty_folder(delete);
    case PASS_FAILED:
        return fail(delete);
    default:
        return true;
    }
}
