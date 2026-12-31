/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which dice are rolled together, and what they show. Plain C. */
#ifndef DICE_SET_H
#define DICE_SET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_DICE     12
#define MAX_MODIFIER 99
/* "3d3+2d4+...+1d100-99" at its longest */
#define SET_LABEL    48

enum die_kind {
    DIE_3, DIE_4, DIE_6, DIE_8, DIE_10, DIE_12, DIE_20, DIE_100, DIE_KINDS
};
extern const uint8_t die_sides[DIE_KINDS];

/* The layout of these is the file's */
struct dice_set {
    uint8_t count[DIE_KINDS];
    int8_t modifier;            /* added to the sum */
};

/* The dice of a set are in the order of their kinds */
struct roll {
    struct dice_set set;
    uint8_t values[MAX_DICE];   /* 0: not rolled yet */
};

/* 1 to MAX_DICE dice, and a modifier in its range */
bool set_is_good(const struct dice_set *set);
int set_dice(const struct dice_set *set);
enum die_kind set_die_kind(const struct dice_set *set, int die);
bool set_equals(const struct dice_set *a, const struct dice_set *b);
/* Nothing changes when the set is full */
void set_add(struct dice_set *set, enum die_kind kind);
void set_remove(struct dice_set *set, enum die_kind kind);
void set_change_modifier(struct dice_set *set, int change);

/* As players write it: "2d6+3" */
void set_label(char label[SET_LABEL], const struct dice_set *set);
void set_range(const struct dice_set *set, int *lowest, int *highest);

/* New values for all dice but those whose bit is set in `held` */
void roll_dice(struct roll *roll, unsigned held);
bool roll_is_done(const struct roll *roll);
/* What the dice may show, for a roll from a file */
bool roll_is_good(const struct roll *roll);
int roll_sum(const struct roll *roll);

#endif
