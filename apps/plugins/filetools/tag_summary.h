/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The tags of many songs at once: what they have in common, and how long
 * they are together, in the core's list of tags. */
#ifndef FILETOOLS_TAG_SUMMARY_H
#define FILETOOLS_TAG_SUMMARY_H

#include "plugin.h"

/* Read them on a screen of its own, and show the list. `songs`: how many
 * there are, for the progress. */
void tag_summary_of_folder(const char *path, int songs);
void tag_summary_of_playlist(const char *path);

/* Or one by one; it is always true, for rb->tagtree_entries_iterate() */
void tag_summary_clear(void);
bool tag_summary_add(const char *path);
/* false: none of them could be read */
bool tag_summary_show(void);

#endif
