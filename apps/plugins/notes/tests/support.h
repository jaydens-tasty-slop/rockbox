/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TEST_SUPPORT_H
#define TEST_SUPPORT_H

#include "plugin.h"

/* An empty directory of the test's own that stands for the card */
void set_card(void);
void write_card_file(const char *path, const void *data, size_t size);
/* Returns the size, or -1 if there is no such file */
long read_card_file(const char *path, char *data, size_t size);
void remove_card_file(const char *path);
void empty_card_folder(const char *folder);
int count_card_files(const char *folder);

/* After so many more bytes the card is full; -1: never */
extern long bytes_until_full;
/* So many more calls work, and then `failing_calls` don't: a bad card, or
 * with INT_MAX a player that has lost its power. -1: all work. */
extern int calls_until_failure, failing_calls;
extern bool folder_has_fault;      /* what isn't there can't be known */

#endif
