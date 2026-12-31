/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Does a name have the words someone typed? Capitals and accents make no
 * difference ("bjork" finds "Björk", and the other way round), in Latin,
 * Greek and Cyrillic letters; nor does the Hamza on an Arabic Alef. */
#ifndef FILETOOLS_TEXT_MATCH_H
#define FILETOOLS_TEXT_MATCH_H

#include "plugin.h"

/* What a person types, and its folded form, which is never much longer */
#define TYPED_SIZE   64
#define FOLDED_WORDS (3 * TYPED_SIZE)

struct text_query {
    int count;
    char words[FOLDED_WORDS];       /* folded, each ended by a 0 */
};

/* Words are separated by spaces or '*' and may come in any order. false:
 * there is nothing to look for */
bool query_set(struct text_query *query, const char *typed);
/* Are all of the words in it? */
bool query_matches(const struct text_query *query, const char *name);

/* `text` in small letters without accents, cut to fit */
void text_fold(char *folded, size_t size, const char *text);

#endif
