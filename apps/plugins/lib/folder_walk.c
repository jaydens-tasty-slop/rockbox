/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "folder_walk.h"

struct walk shared_walk;

bool path_add(char *path, const char *name)
{
    size_t length = rb->strlen(path);
    bool needs_slash = length == 0 || path[length - 1] != '/';

    if (length + needs_slash + rb->strlen(name) >= MAX_PATH)
        return false;
    if (needs_slash)
        path[length++] = '/';
    rb->strcpy(path + length, name);
    return true;
}

bool path_is_special(const char *name, unsigned attribute)
{
    return rb->strcmp(name, ".") == 0 || rb->strcmp(name, "..") == 0 ||
           (attribute & (ATTR_LINK | ATTR_VOLUME));
}

/* ---- the folders waiting to be visited ---- */

static bool has_names(const struct walk *walk)
{
    return walk->names_used > walk->levels[walk->depth].names_start;
}

static bool add_name(struct walk *walk, const char *name)
{
    int size = rb->strlen(name) + 1;
    int room = WALK_NAMES_SIZE - walk->names_used;

    if (has_names(walk))
        room -= MAX_PATH;
    if (size > room)
        return false;
    rb->memcpy(walk->names + walk->names_used, name, size);
    walk->names_used += size;
    return true;
}

/* The name last added. It stays readable until the next is added. */
static const char *take_name(struct walk *walk)
{
    int start = walk->names_used - 1;

    while (start > walk->levels[walk->depth].names_start &&
           walk->names[start - 1] != '\0')
        start--;
    walk->names_used = start;
    return walk->names + start;
}

/* ---- the folder being read ---- */

static void close_folder(struct walk *walk)
{
    if (walk->dir)
        rb->closedir(walk->dir);
    walk->dir = NULL;
}

/* Open walk->path and go past the entries that were read before */
static bool open_folder(struct walk *walk)
{
    struct walk_level *level = &walk->levels[walk->depth];

    walk->dir = rb->opendir(walk->path);
    walk->entry_index = 0;
    level->unfinished = false;
    if (!walk->dir)
        return false;
    while (walk->entry_index < level->resume_at && rb->readdir(walk->dir)) {
        walk->entry_index++;
        rb->yield();
    }
    return true;
}

static enum walk_found found_file(struct walk *walk, const char *name,
                                  unsigned long bytes)
{
    walk->bytes = bytes;
    walk->path_fits = path_add(walk->path, name);
    if (walk->path_fits)
        walk->name = path_name(walk->path);
    else {
        walk->name = name;
        walk->too_long++;
    }
    return WALK_FILE;
}

static enum walk_found read_entry(struct walk *walk)
{
    struct walk_level *level = &walk->levels[walk->depth];
    struct dirent *entry = rb->readdir(walk->dir);

    if (!entry) {
        close_folder(walk);
        return WALK_NOTHING;
    }

    struct dirinfo info = rb->dir_get_info(walk->dir, entry);
    if (path_is_special(entry->d_name, info.attribute)) {
        walk->entry_index++;
        return WALK_NOTHING;
    }
    if (!(info.attribute & ATTR_DIRECTORY)) {
        walk->entry_index++;
        /* FAT sizes go to 4 GiB, off_t may not */
        return found_file(walk, entry->d_name, (uint32_t)info.size);
    }
    if (!add_name(walk, entry->d_name)) {
        /* visit the ones we have, then come back for the rest */
        level->resume_at = walk->entry_index;
        level->unfinished = true;
        close_folder(walk);
        return WALK_NOTHING;
    }
    walk->entry_index++;
    return WALK_NOTHING;
}

static enum walk_found enter(struct walk *walk, const char *name)
{
    if (walk->depth == WALK_MAX_DEPTH || !path_add(walk->path, name)) {
        walk->too_long++;
        return WALK_NOTHING;
    }
    walk->depth++;
    walk->levels[walk->depth] = (struct walk_level){
        .path_length = rb->strlen(walk->path),
        .names_start = walk->names_used,
    };
    walk->name = path_name(walk->path);
    if (!open_folder(walk))
        walk->unreadable++;
    return WALK_ENTER;
}

/* ---- the walk ---- */

bool walk_start(struct walk *walk, const char *folder)
{
    rb->memset(walk, 0, sizeof(*walk));
    rb->strlcpy(walk->path, folder, sizeof(walk->path));
    walk->levels[0].path_length = rb->strlen(walk->path);
    walk->name = path_name(walk->path);
    return open_folder(walk);
}

enum walk_found walk_next(struct walk *walk)
{
    if (walk->leaving) {
        /* the caller has seen the folder's path */
        if (walk->depth == 0)
            return WALK_DONE;
        walk->leaving = false;
        walk->depth--;
    }

    struct walk_level *level = &walk->levels[walk->depth];
    walk->path[level->path_length] = '\0';

    if (walk->dir)
        return read_entry(walk);
    if (has_names(walk))
        return enter(walk, take_name(walk));
    if (level->unfinished) {
        if (!open_folder(walk))
            walk->unreadable++;
        return WALK_NOTHING;
    }
    walk->leaving = true;
    walk->name = path_name(walk->path);
    return WALK_LEAVE;
}

void walk_stop(struct walk *walk)
{
    close_folder(walk);
}
