/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "search.h"
#include "../filetools/text_match.h"

enum match { MATCH_EXACT, MATCH_START, MATCH_WITHIN, MATCH_NONE };

static char folded_query[2 * QUERY_SIZE];
static unsigned char by_name[ELEMENT_COUNT];    /* their numbers */

/* The first letter in a list by name, without its accent */
static ucschar_t first_letter(const char *folded)
{
    ucschar_t letter;

    rb->utf8decode((const unsigned char *)folded, &letter);
    return letter;
}

/* What an element is listed by: its name, but its symbol where names are
 * Chinese characters, which nobody knows an order of */
static void get_sort_name(int number, char *folded, size_t size)
{
    enum { FIRST_CHINESE = 0x2E80 };
    char symbol[4];

    text_fold(folded, size, name_of(number));
    if (first_letter(name_of(ELEMENT_COUNT / 2)) >= FIRST_CHINESE)
        text_fold(folded, size, get_fact(number, SYMBOL, symbol,
                                         sizeof(symbol)));
}

static int compare_names(const void *a, const void *b)
{
    char name[40], other_name[40];

    get_sort_name(*(const unsigned char *)a, name, sizeof(name));
    get_sort_name(*(const unsigned char *)b, other_name, sizeof(other_name));
    return rb->strcmp(name, other_name);
}

void sort_elements(void)
{
    for (int i = 0; i < ELEMENT_COUNT; i++)
        by_name[i] = i + 1;
    rb->qsort(by_name, ELEMENT_COUNT, sizeof(by_name[0]), compare_names);
}

static enum match match_text(const char *text, bool within)
{
    char folded[40];
    const char *place;

    text_fold(folded, sizeof(folded), text);
    if (rb->strcmp(folded, folded_query) == 0)
        return MATCH_EXACT;
    place = rb->strstr(folded, folded_query);
    if (place == folded)
        return MATCH_START;
    return within && place ? MATCH_WITHIN : MATCH_NONE;
}

static enum match match_element(int number)
{
    enum match best;
    const char *other;
    char text[16];

    rb->snprintf(text, sizeof(text), "%d", number);
    best = match_text(text, false);
    best = MIN(best, match_text(get_fact(number, SYMBOL, text, sizeof(text)),
                                false));
    best = MIN(best, match_text(name_of(number), true));
    other = also_called(number, text, sizeof(text));
    return other ? MIN(best, match_text(other, true)) : best;
}

ucschar_t letter_in_list(int number)
{
    char name[40];

    get_sort_name(number, name, sizeof(name));
    return first_letter(name);
}

int search_elements(const char *query, unsigned char *found)
{
    int count = 0;

    text_fold(folded_query, sizeof(folded_query), query);
    for (enum match match = MATCH_EXACT; match < MATCH_NONE; match++)
        for (int i = 0; i < ELEMENT_COUNT; i++)
            if (match_element(by_name[i]) == match)
                found[count++] = by_name[i];
    return count;
}
