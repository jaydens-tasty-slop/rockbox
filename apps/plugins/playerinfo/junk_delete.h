/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The only code here that deletes. It takes one file or one folder with all
 * that is in it, in small steps.
 *
 * - A path that isn't plainly inside the card's root is refused, and so is
 *   Rockbox's own folder.
 * - A link goes itself; what it points to stays.
 * - At the first thing that can't be deleted it gives up on the item and
 *   says so: it never tries the same thing twice. */
#ifndef PLAYERINFO_JUNK_DELETE_H
#define PLAYERINFO_JUNK_DELETE_H

#include "plugin.h"

struct junk_delete {
    int files, folders;         /* deleted so far */
    uint64_t bytes;
    bool failed;                /* some of it is still there */

    /* its own */
    char path[MAX_PATH];
    int item_length;            /* path[] never gets shorter than the item */
    bool is_folder;
    uint64_t file_bytes;
};

/* `bytes`: a file's size, for the count */
void junk_delete_start(struct junk_delete *delete, const char *path,
                       bool is_folder, uint64_t bytes);
/* false: finished, or failed */
bool junk_delete_step(struct junk_delete *delete);

/* May this be deleted at all? */
bool junk_path_is_safe(const char *path);

#endif
