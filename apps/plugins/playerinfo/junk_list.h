/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What counts as junk: names of files and folders that computers leave on a
 * card, in groups. The list is disktidy.config on the card; what the user
 * chose (and entries added by hand) is disktidy_custom.config beside it, in
 * the same format, so both still work with the older Disk Tidy. */
#ifndef PLAYERINFO_JUNK_LIST_H
#define PLAYERINFO_JUNK_LIST_H

#include "plugin.h"

#define JUNK_MAX_TYPES 64

struct junk_type {
    char pattern[64];           /* a name, with at most one '*' in it; or a
                                 * group's title */
    bool is_group;
    bool is_folder;
    bool wanted;                /* look for it */
};

extern struct junk_type junk_types[JUNK_MAX_TYPES];
extern int junk_type_count;

/* false: there is no list on the card */
bool junk_list_load(void);
/* Only if something was changed */
void junk_list_save(void);

/* On a group's title: all of its types */
void junk_list_toggle(int index);
/* A group is wanted when all of its types are */
bool junk_list_is_wanted(int index);
int junk_list_count(bool wanted_only);

bool junk_list_matches(const char *name, bool is_folder);

#endif
