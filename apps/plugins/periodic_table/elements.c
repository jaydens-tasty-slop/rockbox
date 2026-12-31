/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "elements.h"
#include "elements_data.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/periodic_table.h"

_Static_assert(ARRAYLEN(elements) == ELEMENT_COUNT, "elements are missing");
_Static_assert(ELEMENT_OGANESSON - ELEMENT_HYDROGEN == ELEMENT_COUNT - 1,
               "names are missing, or not in the order of the elements");

/* The number of the last element of each period: a noble gas */
static const unsigned char period_ends[] = { 0, 2, 10, 18, 36, 54, 86, 118 };

enum category category_of(int number)
{
    return elements[number - 1].category;
}

const char *name_of(int number)
{
    return ui_tr(ELEMENT_HYDROGEN + number - 1);
}

/* These have no Latin name to give, but some languages a second one */
static const char *second_name(int number)
{
    enum { ALUMINIUM = 13, SULFUR = 16 };

    return ui_tr(number == ALUMINIUM ? ELEMENT_ALSO_ALUMINIUM :
                 number == SULFUR ? ELEMENT_ALSO_SULFUR
                                  : ELEMENT_ALSO_CAESIUM);
}

const char *also_called(int number, char *text, size_t size)
{
    const char *other = get_fact(number, ALSO_CALLED, text, size);

    if (other && *other == '+')
        other = second_name(number);
    /* Natrium is no other name in German */
    return other && rb->strcmp(other, name_of(number)) ? other : NULL;
}

int neighbour(int number, int step)
{
    return (number - 1 + step + ELEMENT_COUNT) % ELEMENT_COUNT + 1;
}

const char *fact_start(int number, enum fact fact)
{
    const char *start = elements[number - 1].facts;

    while (fact-- > 0)
        start = rb->strchr(start, '|') + 1;
    return start;
}

const char *get_fact(int number, enum fact fact, char *text,
                            size_t size)
{
    const char *start = fact_start(number, fact);
    int length = rb->strchr(start, '|') - start;

    rb->snprintf(text, size, "%.*s", length, start);
    return length ? text : NULL;
}

int period_of(int number)
{
    int period = 1;

    while (number > period_ends[period])
        period++;
    return period;
}

int place_in_period(int number)
{
    return number - period_ends[period_of(number) - 1];
}

bool is_f_series(int number)
{
    enum category category = category_of(number);

    return category == LANTHANIDE || category == ACTINIDE;
}

int group_of(int number)
{
    int period = period_of(number);
    int from_start = place_in_period(number);
    int group = 18 - (period_ends[period] - number);

    if (from_start <= 2 && group != 18)
        return from_start;
    return group > 2 ? group : 0;
}

char block_of(int number)
{
    int group = group_of(number);

    if (group == 0)
        return 'f';
    if (group <= 2 || number == 2)
        return 's';
    return group > 12 ? 'p' : 'd';
}

enum state state_of(int number)
{
    enum { ROOM_TEMPERATURE = 25 };
    const char *melts = fact_start(number, MELTS);
    const char *boils = fact_start(number, BOILS);

    if (*boils == 's')
        return SOLID;
    if (*boils != '|' && rb->atoi(boils) < ROOM_TEMPERATURE)
        return GAS;
    if (*melts == '|')
        return STATE_NOT_KNOWN;
    return rb->atoi(melts) < ROOM_TEMPERATURE ? LIQUID : SOLID;
}
