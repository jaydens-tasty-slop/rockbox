/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What an app keeps in a file, for savers_test.c: a number, put somewhere in
 * its data. The app's own code loads and saves it. */
#ifndef STORE_H
#define STORE_H

#include "../player.h"

extern const char *const store_name;
extern const bool store_is_settings;    /* a power cut may lose it */

void store_load(void);
int store_number(void);                 /* 0 with the defaults */
void store_set(int number);
bool store_save(void);                  /* false: it may not be saved, or
                                         * the app doesn't say */

#endif
