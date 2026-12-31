/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Looking for junk on the card and keeping what was found, for the user to
 * see before anything is deleted. Deletes nothing itself. */
#ifndef PLAYERINFO_JUNK_FIND_H
#define PLAYERINFO_JUNK_FIND_H

#include "plugin.h"

struct junk_item {
    uint64_t bytes;             /* a folder's: everything in it */
    int files;
    int path;                   /* where its path is; see junk_path() */
    bool is_folder;
    bool chosen;                /* to be deleted */
};

struct junk_total { int items, files; uint64_t bytes; };

/* Only what is junk itself is an item; what is in a junk folder counts in
 * the folder's. false: no memory for it, or the card can't be read */
bool junk_find_start(void);
/* false: finished */
bool junk_find_step(void);
void junk_find_stop(void);
/* The folder it is in */
const char *junk_find_place(void);

int junk_item_count(void);
struct junk_item *junk_item(int index);
const char *junk_path(const struct junk_item *item);
struct junk_total junk_chosen_total(void);
/* true: there was more than the memory holds; look again after deleting */
bool junk_find_was_cut_short(void);
void junk_forget(void);

#endif
