/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The elements by name, and those that a query finds. Capitals and accents
 * make no difference. */
#ifndef PERIODIC_TABLE_SEARCH_H
#define PERIODIC_TABLE_SEARCH_H

#include "elements.h"

#define QUERY_SIZE 40

/* In the player's language: before the first search */
void sort_elements(void);
/* Writes the numbers, the best matches first and each kind by name, and
 * returns how many. An empty query finds all. */
int search_elements(const char *query, unsigned char *found);
/* The letter it stands under in the list */
ucschar_t letter_in_list(int number);

#endif
