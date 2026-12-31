/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Each dart has a price, for how hard it is to hit and how good it is to
 * miss; the cheapest route is the answer. */
#include "score_checkout.h"

#define TOO_MUCH      9999
#define PRICE_A_DART  18
#define HIGHEST_VALUE 60

/* On the way: a single, or else a high treble */
static int price_on_the_way(dart thrown)
{
    int number = dart_number(thrown);

    if (number == BULL)
        return dart_times(thrown) == 1 ? 16 : 34;
    if (dart_times(thrown) == 1)
        return 10;
    return dart_times(thrown) == 3 ? 40 - number : 60 - number;
}

/* A missed double 16 may be a single 16, which leaves double 8, and so on;
 * odd ones leave nothing */
static int price_of_double(int number)
{
    switch (number) {
    case 20:
        return 0;
    case 16:
        return 1;
    case BULL:
        return 30;
    case 8: case 12: case 18: case 10:
        return 3;
    default:
        return number % 2 ? 8 : 5;
    }
}

static int price_at_the_end(dart thrown, bool any_checkout)
{
    if (dart_times(thrown) == 2)
        return price_of_double(dart_number(thrown));
    return any_checkout ? price_on_the_way(thrown) : TOO_MUCH;
}

/* ---- darts by their number ---- */

#define NUMBER_COUNT 21                 /* 1 to 20 and the bull */
#define DART_COUNT   (3 * NUMBER_COUNT)

static dart dart_at(int index)
{
    int number = index % NUMBER_COUNT + 1;

    return DART(index / NUMBER_COUNT + 1, number == 21 ? BULL : number);
}

/* The cheapest dart on the way for each value, 0 if there is none */
static const dart *darts_by_value(void)
{
    static dart cheapest[HIGHEST_VALUE + 1];

    if (cheapest[HIGHEST_VALUE])
        return cheapest;
    for (int i = 0; i < DART_COUNT; i++) {
        dart thrown = dart_at(i);

        if (!dart_is_possible(thrown))
            continue;
        dart *best = &cheapest[dart_value(thrown)];
        if (!*best || price_on_the_way(thrown) < price_on_the_way(*best))
            *best = thrown;
    }
    return cheapest;
}

/* ---- routes ---- */

struct route { int price, count; dart darts[DARTS_A_VISIT]; };

/* The cheapest `count` darts that make up `value`, large ones first; with
 * the dart to end with there are never more than two */
static struct route on_the_way(int value, int count)
{
    const dart *by_value = darts_by_value();
    struct route best = { .price = TOO_MUCH };

    if (count == 0 && value == 0)
        best.price = 0;
    if (count == 1 && value > 0 && value <= HIGHEST_VALUE && by_value[value])
        best = (struct route){ price_on_the_way(by_value[value]), 1,
                               { by_value[value] } };
    for (int first = HIGHEST_VALUE; count == 2 && first * 2 >= value;
         first--) {
        int second = value - first;
        if (second <= 0 || !by_value[first] || !by_value[second])
            continue;
        int price = price_on_the_way(by_value[first]) +
                    price_on_the_way(by_value[second]);
        if (price < best.price)
            best = (struct route){ price, 2,
                                   { by_value[first], by_value[second] } };
    }
    return best;
}

int checkout_find(int left, int darts, bool any_checkout,
                  dart route[DARTS_A_VISIT])
{
    struct route best = { .price = TOO_MUCH };

    if (left > DARTS_A_VISIT * HIGHEST_VALUE)
        return 0;
    for (int i = 0; i < darts * DART_COUNT; i++) {
        dart last = dart_at(i % DART_COUNT);
        int before = i / DART_COUNT;    /* darts before the last */

        if (!dart_is_possible(last))
            continue;
        struct route way = on_the_way(left - dart_value(last), before);
        way.price += price_at_the_end(last, any_checkout) +
                     before * PRICE_A_DART;
        if (way.price >= best.price)
            continue;
        way.darts[way.count++] = last;
        best = way;
    }
    for (int i = 0; i < best.count; i++)
        route[i] = best.darts[i];
    return best.count;
}
