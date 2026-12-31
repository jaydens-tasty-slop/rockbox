/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Checks on the PC that the dice are fair and that sets and rolls add up. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dice_random.h"
#include "../dice_set.h"
#include "../dice_solid.h"

#define THROWS   2000000
#define MOST     1000

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("line %d: %s\n", __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

/* How many standard deviations chi squared is from what chance gives */
static double surprise(const int *found, int kinds, double expected)
{
    double chi_squared = 0;

    for (int i = 0; i < kinds; i++)
        chi_squared += (found[i] - expected) * (found[i] - expected) /
                       expected;
    return (chi_squared - (kinds - 1)) / sqrt(2.0 * (kinds - 1));
}

static void check_die(int sides)
{
    static int found[MOST];
    double off;

    memset(found, 0, sizeof(found));
    for (int i = 0; i < THROWS; i++) {
        int value = random_between(1, sides);
        CHECK(value >= 1 && value <= sides);
        found[value - 1]++;
    }
    off = surprise(found, sides, (double)THROWS / sides);
    printf("d%-4d chi squared is %+.2f deviations from chance\n", sides, off);
    CHECK(fabs(off) < 5);
}

/* A throw says nothing about the next one */
static void check_pairs(void)
{
    int found[36] = { 0 }, last = random_between(0, 5);
    double off;

    for (int i = 0; i < THROWS; i++) {
        int value = random_between(0, 5);
        found[last * 6 + value]++;
        last = value;
    }
    off = surprise(found, 36, THROWS / 36.0);
    printf("pairs chi squared is %+.2f deviations from chance\n", off);
    CHECK(fabs(off) < 5);
}

/* Of all 2^32 words each number gets the same share: those that are used run
 * without a gap to the last one, and their count can be divided evenly */
static void check_shares(void)
{
    for (uint32_t count = 1; count <= 1000; count++) {
        uint32_t left_over = (uint32_t)((1ull << 32) % count), number;

        CHECK(((1ull << 32) - left_over) % count == 0);
        if (left_over)
            CHECK(!random_share(left_over - 1, count, &number));
        CHECK(random_share(left_over, count, &number));
        CHECK(number == left_over % count);
        CHECK(random_share(0xffffffff, count, &number));
    }
}

/* Starts one tick apart have nothing in common */
static void check_starts(void)
{
    int found[20] = { 0 };

    for (uint32_t tick = 0; tick < 200000; tick++) {
        random_stir(tick);
        found[random_between(0, 19)]++;
    }
    CHECK(fabs(surprise(found, 20, 10000)) < 5);
}

static void check_sets(void)
{
    struct dice_set set = { { 0 }, 0 };
    char label[SET_LABEL];
    int lowest, highest;

    CHECK(!set_is_good(&set));
    set_add(&set, DIE_6);
    set_add(&set, DIE_6);
    set_change_modifier(&set, 3);
    set_label(label, &set);
    CHECK(!strcmp(label, "2d6+3"));
    set_range(&set, &lowest, &highest);
    CHECK(lowest == 5 && highest == 15);
    CHECK(set_die_kind(&set, 1) == DIE_6);
    set_add(&set, DIE_100);
    CHECK(set_die_kind(&set, 2) == DIE_100);

    for (int i = 0; i < 40; i++)
        set_add(&set, i % DIE_KINDS);
    CHECK(set_dice(&set) == MAX_DICE && set_is_good(&set));
    for (int i = 0; i < 300; i++)
        set_change_modifier(&set, -1);
    CHECK(set.modifier == -MAX_MODIFIER);
    set_label(label, &set);
    CHECK(strlen(label) < SET_LABEL);
    printf("a long label: %s\n", label);
}

static void check_rolls(void)
{
    struct roll roll = { { { [DIE_4] = 3, [DIE_20] = 2 }, -4 }, { 0 } };
    struct roll before;

    CHECK(!roll_is_done(&roll) && roll_is_good(&roll));
    roll_dice(&roll, 0xffff);           /* nothing to hold yet: all roll */
    for (int i = 0; i < 100000; i++) {
        unsigned held = random_between(0, 31);
        int sum = -4;

        before = roll;
        roll_dice(&roll, held);
        CHECK(roll_is_good(&roll) && roll_is_done(&roll));
        for (int die = 0; die < 5; die++) {
            sum += roll.values[die];
            if (held & 1u << die)
                CHECK(roll.values[die] == before.values[die]);
        }
        CHECK(sum == roll_sum(&roll));
    }
    roll.values[1] = 5;
    CHECK(!roll_is_good(&roll));
}

/* Whatever way a die rolls it ends with its face to the viewer, and stays a
 * solid on the way */
static void check_turns(void)
{
    for (int shape = 0; shape < SOLID_COUNT; shape++)
        for (int f = 0; f < solids[shape].face_count; f++) {
            const struct solid_face *face = &solids[shape].faces[f];
            struct turn end = turn_to_face(face, 0, 0, 0);
            struct point front = turn_point(&end, face->normal);
            struct turn rolled = turn_rolling(&end, 600, -800, 0);
            struct point still = turn_point(&rolled, face->normal);

            CHECK(front.z > 985 && abs(front.x) < 12 && abs(front.y) < 12);
            CHECK(abs(still.z - front.z) < 12);
            CHECK(turn_point(&end, face->up).y > 985);
            rolled = turn_rolling(&end, 600, -800, 9000);
            front = turn_point(&rolled, face->normal);
            CHECK(abs(front.z) < 25);
        }
}

static void check_opposites(void)
{
    for (int shape = SOLID_CUBE; shape < SOLID_COUNT; shape++) {
        const struct solid *solid = &solids[shape];

        for (int f = 0; f < solid->face_count; f++) {
            struct point a = solid->faces[f].normal;
            struct point b = solid->faces[solid->face_count - 1 - f].normal;
            CHECK(a.x == -b.x && a.y == -b.y && a.z == -b.z);
        }
    }
}

int main(void)
{
    static const int counts[] = { 2, 3, 4, 6, 8, 10, 12, 20, 100, 777 };

    random_stir(20261222);
    for (unsigned i = 0; i < sizeof(counts) / sizeof(counts[0]); i++)
        check_die(counts[i]);
    check_pairs();
    check_shares();
    check_starts();
    check_sets();
    check_rolls();
    check_turns();
    check_opposites();
    printf("dice: all good\n");
    return 0;
}
