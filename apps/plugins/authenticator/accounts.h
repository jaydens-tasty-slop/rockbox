/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The accounts and their file. All of them are in memory; every change is on
 * the card before the function that makes it returns, or it isn't made. */
#ifndef AUTHENTICATOR_ACCOUNTS_H
#define AUTHENTICATOR_ACCOUNTS_H

#include "plugin.h"

#define NAME_SIZE   50
#define SECRET_SIZE 256
#define MOST_DIGITS 9
#define MOST_PERIOD 86400

#define USUAL_DIGITS 6
#define USUAL_PERIOD 30

/* The layout is the file's, which otp.c reads and writes too */
struct account {
    char name[NAME_SIZE];
    uint8_t is_timed;           /* else it is counted */
    uint64_t counter_or_period; /* the next code's counter, or seconds */
    int32_t digits;
    uint8_t secret[SECRET_SIZE];
    int32_t secret_length;
};

enum accounts_state {
    ACCOUNTS_READY,             /* also: there is no file yet */
    ACCOUNTS_DAMAGED,           /* those that could be read are here */
    ACCOUNTS_UNREADABLE,        /* the card doesn't give the file */
    ACCOUNTS_TOO_MANY,          /* the first ones are here */
    ACCOUNTS_CARD_FAULT,        /* what could be read is here */
};

struct accounts {
    struct account *of;
    int count, most;
    int32_t zone;               /* the player's clock less UTC, in seconds */
    enum accounts_state state;  /* only READY ones can be changed */
    bool has_file;
};
extern struct accounts accounts;

enum accounts_result {
    ACCOUNTS_SAVED,
    ACCOUNTS_NOT_SAVED,         /* the card is full, or fails */
    ACCOUNTS_HALF_SAVED,        /* the card failed halfway: the next start or
                                 * change most likely finds it saved. Until
                                 * then it isn't made here. */
    ACCOUNTS_READ_ONLY,         /* see `state` */
    ACCOUNTS_CHANGED_OUTSIDE,   /* by a computer: they were read again */
    ACCOUNTS_FULL,              /* no memory for another */
};

void accounts_load(void *memory, size_t size);
/* Read the file again */
void accounts_reload(void);

/* false: a code can't be made from what it holds */
bool account_is_usable(const struct account *account);
uint32_t account_period(const struct account *account);

/* The account with that name, or -1 */
int accounts_find(const char *name);

/* In memory only, for several at once: then accounts_save_added(), which
 * drops them again if it fails */
bool accounts_append(const struct account *account);
enum accounts_result accounts_save_added(int count_before);

enum accounts_result accounts_add(const struct account *account);
enum accounts_result accounts_replace(int index,
                                      const struct account *account);
enum accounts_result accounts_remove(int index);
enum accounts_result accounts_remove_all(void);
enum accounts_result accounts_swap(int index, int other);
enum accounts_result accounts_set_zone(int32_t zone);
/* The code of a counted account. The counter is on the card before the code
 * is given: the same code is never given twice. */
enum accounts_result accounts_use_counter(int index, int *code);

/* A damaged file is kept under another name, and what could be read of it
 * takes its place */
enum accounts_result accounts_set_damaged_aside(void);
/* Those kept so: they have keys in them too */
bool accounts_have_aside(void);
bool accounts_remove_aside(void);       /* false: one is left */

/* For who wants to delete the only other copy. Both open the file again. */
bool accounts_are_on_card(void);        /* all, as they are in memory */
bool accounts_read_saved(int index, struct account *account);

#endif
