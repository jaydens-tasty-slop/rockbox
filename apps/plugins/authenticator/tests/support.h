/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TEST_SUPPORT_H
#define TEST_SUPPORT_H

#include "plugin.h"

extern long bytes_until_full;       /* -1: the card has room */
/* The card does this many more things; the one after is cut in the middle
 * and all others fail, as when the player stops or the card is pulled.
 * -1: it goes on. */
extern long actions_until_stop;
extern long actions_done;
extern bool writes_go_bad;          /* and nothing says so */
extern bool reads_fail;
extern bool folder_has_fault;      /* what isn't there can't be known */
extern struct tm test_time;
extern long test_tick;

void set_card(const char *directory);
const char *on_card(const char *path);
void write_card_file(const char *path, const void *data, size_t size);
long read_card_file(const char *path, void *data, size_t size);
void empty_card(void);

/* otp.c itself, as it is in the tree */
bool old_load(void);
void old_save(void);
int old_count(void);
const void *old_account(int index);
int old_zone(void);
void old_set_zone(int zone);
int old_zone_of(const char *label);
void old_import(const char *path);
int old_code(const uint8_t *secret, size_t length, uint64_t counter,
             int digits);

#endif
