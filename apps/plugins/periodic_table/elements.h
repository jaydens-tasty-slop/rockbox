/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Periodic Table knows about the elements. They are numbered from 1. */
#ifndef PERIODIC_TABLE_ELEMENTS_H
#define PERIODIC_TABLE_ELEMENTS_H

#include "plugin.h"

#define ELEMENT_COUNT 118

enum category {
    NONMETAL, NOBLE_GAS, ALKALI, ALKALINE_EARTH, METALLOID, HALOGEN,
    POST_TRANSITION, TRANSITION, LANTHANIDE, ACTINIDE, UNCLASSIFIED,
    CATEGORY_COUNT
};

/* The facts, with '|' after each */
enum fact {
    SYMBOL,
    MASS,           /* IUPAC 2024, abridged to five digits; [n]: has none,
                     * the mass number of the longest-lived isotope */
    ELECTRONS,      /* of the neutral atom */
    MELTS,          /* degrees Celsius at 1 atm; "-": doesn't, there */
    BOILS,          /* the same; "s" first: sublimes */
    DENSITY,        /* near room temperature: g/cm3, of gases g/L */
    NEGATIVITY,     /* Pauling's scale */
    DISCOVERED,     /* a year; "~" first: about; "<": before; "0": antiquity */
    ALSO_CALLED,    /* its Latin name; "+": also_called() has another */
    FACT_COUNT
};

/* At 25 degrees */
enum state { STATE_NOT_KNOWN, SOLID, LIQUID, GAS };

enum category category_of(int number);
/* In the player's language, and valid as ui_tr()'s are */
const char *name_of(int number);
/* Another name: the Latin one, or another in the language. NULL: none */
const char *also_called(int number, char *text, size_t size);
/* So many after it, or before; from the last to the first and back */
int neighbour(int number, int step);

/* Where the fact begins; a '|' ends it */
const char *fact_start(int number, enum fact fact);
/* Copies the fact to `text`; returns it, or NULL if it is not known */
const char *get_fact(int number, enum fact fact, char *text, size_t size);

int period_of(int number);
/* 1 for its first element */
int place_in_period(int number);
/* 0: in the f-block, which has no groups */
int group_of(int number);
char block_of(int number);
/* A lanthanide or an actinide */
bool is_f_series(int number);
enum state state_of(int number);

#endif
