/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The passwords and their file. Nothing here draws or asks. */
#ifndef KEYBOX_VAULT_H
#define KEYBOX_VAULT_H

#include "plugin.h"

#define KEYBOX_FILE PLUGIN_APPS_DATA_DIR "/keybox.dat"
#define FIELD_SIZE  32                  /* with the '\0' */
#define MOST_ENTRIES 96                 /* that a file can have */
#define MOST_TO_ADD 94                  /* older versions show no more, and
                                         * lose the rest when they save */

/* Without a title it's "" here */
struct vault_entry {
    char title[FIELD_SIZE], user[FIELD_SIZE], password[FIELD_SIZE];
};

enum vault_file {
    FILE_NONE,                  /* or an empty one: a new list may begin */
    FILE_LOCKED,
    FILE_TOO_SHORT,             /* damaged: nothing in it can be read */
    FILE_UNREADABLE,            /* the card fails, or a save was cut off and
                                 * the card doesn't let it be completed */
};

extern struct vault {
    bool is_open;
    bool is_cut_off;            /* the file's end is missing: these are the
                                 * whole entries before that */
    bool is_read_only;          /* the card has a fault */
    int count;
    struct vault_entry of[MOST_ENTRIES];
} vault;

/* What is on the card? Completes a save that was cut off. */
enum vault_file vault_look(void);

enum vault_opening { VAULT_OPENED, VAULT_WRONG_PASSWORD, VAULT_UNREADABLE };
enum vault_opening vault_open(const char *password);

/* None of what was in it stays in the memory */
void vault_lock(void);

/* Each change is saved at once. If that fails, the vault is as it was. */
enum vault_result {
    VAULT_SAVED,
    VAULT_NOT_SAVED,
    VAULT_HALF_SAVED,           /* the card failed halfway; vault_look() may
                                 * complete it. The vault has the change, but
                                 * takes no more. */
    VAULT_READ_ONLY,
    VAULT_CHANGED_OUTSIDE,      /* the file isn't the one that was opened */
};
enum vault_result vault_create(const char *password);
enum vault_result vault_add(const struct vault_entry *entry);
enum vault_result vault_replace(int index, const struct vault_entry *entry);
enum vault_result vault_remove(int index);
bool vault_has_password(const char *password);
enum vault_result vault_change_password(const char *password);

/* Deletes the file and locks. false: the card doesn't let it. */
bool vault_reset(void);

#endif
