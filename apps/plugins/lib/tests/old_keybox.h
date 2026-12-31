/* SPDX-License-Identifier: GPL-2.0-or-later */
/* keybox.dat as the old plugin writes and reads it, with its own code */
#ifndef OLD_KEYBOX_H
#define OLD_KEYBOX_H

#include "../../keybox/vault.h"

void old_save(const char *password, const struct vault_entry *entries, int count);
/* How many it finds, or -1: "Wrong password" */
int old_load(const char *password, struct vault_entry entries[MOST_ENTRIES]);

#endif
