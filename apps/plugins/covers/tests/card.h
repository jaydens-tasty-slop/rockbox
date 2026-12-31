/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A card in memory that can lose its power. As on FAT, what is written is on
 * the card at once, but a file's new length only when it is closed. */
#ifndef COVERS_TEST_CARD_H
#define COVERS_TEST_CARD_H

#include "plugin.h"

void card_clear(void);
/* After so many more writes nothing reaches the card; -1: never */
void card_cut_power_after(int writes);
bool card_lost_power(void);
/* The player starts again: open files are gone */
void card_restart(void);
/* As if it had so much room, in KiB */
void card_set_free(unsigned long kib);
int card_open_files(void);

#endif
