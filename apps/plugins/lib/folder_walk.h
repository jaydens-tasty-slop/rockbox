/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Going through a folder and everything below it, one small step at a time,
 * so that the caller can do a little, draw, and go on.
 *
 *     walk_start(&walk, "/Music");
 *     while ((found = walk_next(&walk)) != WALK_DONE)
 *         ...
 *     walk_stop(&walk);           (at any time; also when done)
 *
 * It holds one directory open however deep it is, because a small player
 * can have only six open, and its memory is fixed. No folder is too deep or
 * too full for it, except where a path no longer fits MAX_PATH: Rockbox can't
 * open those, and they are counted in `too_long`. Links and other volumes
 * are never followed. */
#ifndef PLUGIN_FOLDER_WALK_H
#define PLUGIN_FOLDER_WALK_H

#include "plugin.h"
#include "lib/ui/ui_path.h"

/* A name takes two bytes of a path at the least */
#define WALK_MAX_DEPTH  (MAX_PATH / 2)
/* Folders seen and not yet visited. The last MAX_PATH bytes are kept for a
 * level that has no other name waiting, so that every level can go on. */
#define WALK_NAMES_SIZE 2048

enum walk_found {
    WALK_NOTHING,               /* a step was done; nothing to tell */
    WALK_FILE,                  /* `name`, `bytes`, and `path` if it fits */
    WALK_ENTER,                 /* `path` is a folder about to be read */
    WALK_LEAVE,                 /* everything in `path` was seen */
    WALK_DONE,
};

struct walk_level {
    unsigned short path_length; /* of the folder */
    unsigned short names_start; /* its waiting folders in `names` */
    int resume_at;              /* entries read before `names` was full */
    bool unfinished;            /* there are more from resume_at on */
};

struct walk {
    /* what was found */
    char path[MAX_PATH];
    const char *name;           /* the last part of the path */
    unsigned long bytes;        /* a file's size */
    bool path_fits;             /* false: the file's path is too long */
    int depth;                  /* folders below the start; 0 in it */
    int too_long;
    int unreadable;             /* folders that could not be opened */

    /* the walk's own */
    DIR *dir;
    int entry_index;
    int names_used;
    bool leaving;
    struct walk_level levels[WALK_MAX_DEPTH + 1];
    char names[WALK_NAMES_SIZE];
};

/* For the jobs, of which one runs at a time: it is large */
extern struct walk shared_walk;

/* false: the folder can't be opened */
bool walk_start(struct walk *walk, const char *folder);
enum walk_found walk_next(struct walk *walk);
void walk_stop(struct walk *walk);

/* path + "/" + name. false, and path unchanged: it would not fit */
bool path_add(char *path, const char *name);

/* An entry to go past: ".", "..", a link or another volume */
bool path_is_special(const char *name, unsigned attribute);

#endif
