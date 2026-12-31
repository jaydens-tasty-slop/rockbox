/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A FAT32 card in memory for the core's FAT code: 40 MB, one sector per
 * cluster, so that a cut can come between any two. Processes forked from this
 * one share it: a power cut ends such a process. */
#ifndef CARD_H
#define CARD_H

#include "core.h"

#define SECTOR 512
/* No test writes behind this: enough to copy to have the card as it was */
#define CARD_IMAGE (3 << 19)
#define CARD_CUT 77                     /* exit status of a process cut off */

struct calls { long from, to; };        /* these fail, counted from 0 */
extern long card_writes, card_reads;
extern long card_cut_at;                /* the write that isn't made, or -1 */
extern struct calls card_failing_writes, card_failing_reads;

extern long card_bad_sector;            /* can't be read or written, or -1 */

void card_make(void);
void card_copy(unsigned char image[CARD_IMAGE]);
void card_put_back(const unsigned char image[CARD_IMAGE]);
bool card_mount(void);
/* All but so many clusters are used from now on */
void card_fill(int clusters_left);

/* A fault at the end of the root folder: the files before it can be found, but
 * not whether one is missing. The loop is behind the second sector, in a longer
 * folder, and card_problem() would never end with it. */
long card_last_folder_sector(void);
void card_loop_folder(void);
#define CARD_FIRST_DATA (32 + 2 * 640)  /* the root folder's first sector */

/* What is wrong with the card's folders and files, or NULL */
const char *card_problem(void);
/* The table of clusters is there twice. They differ only after a cut between
 * the core's two writes. */
bool card_fats_are_same(void);

/* The core links a new cluster to a full folder before it has cleared it on
 * the card. A cut in between makes entries of the old data there, whichever
 * file is made: nothing that a plugin can prevent. */
bool card_folder_was_cut(const unsigned char before[CARD_IMAGE]);
/* Where a file goes on in another sector of the table, the core may link a
 * cluster there before that sector says that it is used. After a cut in
 * between another file can get it too: nothing to prevent either. */
bool card_chain_was_cut(void);

#endif
