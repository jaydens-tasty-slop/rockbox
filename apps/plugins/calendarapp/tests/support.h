/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TEST_SUPPORT_H
#define TEST_SUPPORT_H

#include "plugin.h"

/* The directory that stands for the card; made if it isn't there */
void set_card(const char *directory);
void write_card_file(const char *path, const void *data, size_t size);
/* Returns the size, or -1 if there is no such file. The data gets a 0 after
 * it. */
long read_card_file(const char *path, char *data, size_t size);
void remove_card_file(const char *path);

/* After so many more bytes the card is full; -1: never */
extern long bytes_until_full;
/* The player's clock */
extern struct tm test_time;

#endif
