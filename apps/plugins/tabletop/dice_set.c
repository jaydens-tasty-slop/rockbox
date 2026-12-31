/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "dice_set.h"
#include "dice_random.h"

const uint8_t die_sides[DIE_KINDS] = {
    [DIE_3] = 3, [DIE_4] = 4, [DIE_6] = 6, [DIE_8] = 8, [DIE_10] = 10,
    [DIE_12] = 12, [DIE_20] = 20, [DIE_100] = 100,
};

/* ---- the set ---- */

int set_dice(const struct dice_set *set)
{
    int dice = 0;

    for (int kind = 0; kind < DIE_KINDS; kind++)
        dice += set->count[kind];
    return dice;
}

bool set_is_good(const struct dice_set *set)
{
    int dice = set_dice(set);

    return dice >= 1 && dice <= MAX_DICE &&
           set->modifier >= -MAX_MODIFIER && set->modifier <= MAX_MODIFIER;
}

enum die_kind set_die_kind(const struct dice_set *set, int die)
{
    int kind = 0;

    while (kind < DIE_KINDS - 1 && die >= set->count[kind])
        die -= set->count[kind++];
    return kind;
}

bool set_equals(const struct dice_set *a, const struct dice_set *b)
{
    return !memcmp(a, b, sizeof(*a));
}

void set_add(struct dice_set *set, enum die_kind kind)
{
    if (set_dice(set) < MAX_DICE)
        set->count[kind]++;
}

void set_remove(struct dice_set *set, enum die_kind kind)
{
    if (set->count[kind] > 0)
        set->count[kind]--;
}

void set_change_modifier(struct dice_set *set, int change)
{
    int modifier = set->modifier + change;

    if (modifier >= -MAX_MODIFIER && modifier <= MAX_MODIFIER)
        set->modifier = modifier;
}

void set_range(const struct dice_set *set, int *lowest, int *highest)
{
    *lowest = set_dice(set) + set->modifier;
    *highest = set->modifier;
    for (int kind = 0; kind < DIE_KINDS; kind++)
        *highest += set->count[kind] * die_sides[kind];
}

/* ---- the label ---- */

static char *put_number(char *end, int number)
{
    if (number >= 10)
        end = put_number(end, number / 10);
    *end++ = '0' + number % 10;
    return end;
}

void set_label(char label[SET_LABEL], const struct dice_set *set)
{
    char *end = label;

    for (int kind = 0; kind < DIE_KINDS; kind++) {
        if (!set->count[kind])
            continue;
        if (end != label)
            *end++ = '+';
        end = put_number(end, set->count[kind]);
        *end++ = 'd';
        end = put_number(end, die_sides[kind]);
    }
    if (set->modifier) {
        *end++ = set->modifier < 0 ? '-' : '+';
        end = put_number(end, set->modifier < 0 ? -set->modifier
                                                : set->modifier);
    }
    *end = '\0';
}

/* ---- the roll ---- */

void roll_dice(struct roll *roll, unsigned held)
{
    int dice = set_dice(&roll->set);

    for (int die = 0; die < dice; die++)
        if (!(held & 1u << die) || !roll->values[die])
            roll->values[die] = random_between(
                1, die_sides[set_die_kind(&roll->set, die)]);
}

bool roll_is_done(const struct roll *roll)
{
    return roll->values[0] != 0;
}

bool roll_is_good(const struct roll *roll)
{
    if (!set_is_good(&roll->set))
        return false;
    for (int die = 0; die < set_dice(&roll->set); die++)
        if (roll->values[die] > die_sides[set_die_kind(&roll->set, die)] ||
            !roll->values[die] != !roll->values[0])
            return false;
    return true;
}

int roll_sum(const struct roll *roll)
{
    int sum = roll->set.modifier;

    for (int die = 0; die < set_dice(&roll->set); die++)
        sum += roll->values[die];
    return sum;
}
