/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a game keeps between two runs: one struct in one file. */
#ifndef CARDS_CARD_SAVE_H
#define CARDS_CARD_SAVE_H

#include "plugin.h"

/* false: no file, one of another version, or damaged; *data is rubbish then.
 * The path and the data have to last. */
bool card_save_read(const char *path, uint32_t version, void *data,
                    size_t size);
/* card_save_read() failed because of the card. Nothing is saved then. */
bool card_save_is_unread(void);
/* The same data, into the same file. false: it may not be there, or the old
 * file couldn't be read and stays. */
bool card_save_write(uint32_t version);

#endif
