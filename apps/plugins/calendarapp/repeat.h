/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rules for events that repeat: which days they are on. They can say what
 * the common rules of calendar files (RFC 5545's RRULE) say. */
#ifndef CALENDAR_REPEAT_H
#define CALENDAR_REPEAT_H

#include "dates.h"

enum frequency { ONCE, DAILY, WEEKLY, MONTHLY, YEARLY };

/* All zero: once. A set that is empty doesn't limit the rule: the event is
 * then on the weekday, day or month of its first day. */
struct repeat {
    uint16_t interval;          /* 2: every second week, month... */
    uint8_t frequency;
    uint8_t weekdays;           /* bit 0: Monday */
    uint8_t week_start;         /* where weeks begin when only some count */
    int8_t position;            /* of the days the rest gives in a month only
                                 * the 1st, 2nd..., -1: the last. 0: all */
    int8_t day_shift;           /* how many days the event is shown after the
                                 * day the rule is about (time zones) */
    uint8_t none;               /* no gaps: rules are compared as memory */
    uint16_t ordinals;          /* which of the month's Mondays: bits 0..4 the
                                 * first to the fifth, 5..9 the last to the
                                 * fifth last. 0: all of them */
    uint16_t months;            /* bit 0: January */
    uint32_t month_days;        /* bit 0: the 1st */
    uint32_t last_days;         /* bit 0: the month's last day */
};

_Static_assert(sizeof(struct repeat) == 20, "a gap in struct repeat");

#define FIRST_LAST_ORDINAL 5            /* the bit of "the last Monday" */

/* The first day from `from` to `limit` that the rule gives for an event that
 * begins on `start`; NO_DAY if there is none */
int repeat_next(const struct repeat *repeat, int start, int from, int limit);

/* Leave out of the rule what its first day says anyway, so that events that
 * repeat alike have the same rule */
void repeat_simplify(struct repeat *repeat, int start);

/* The rules a user can choose. In months without the day (31st, 29 February)
 * they give the month's last day. */
enum repeat_choice {
    REPEAT_ONCE, REPEAT_DAILY, REPEAT_WEEKLY, REPEAT_TWO_WEEKS,
    REPEAT_MONTHLY, REPEAT_YEARLY, REPEAT_CHOICES
};
struct repeat repeat_from_choice(enum repeat_choice choice, struct date start);
/* The choice that gives this rule; REPEAT_CHOICES if none does */
enum repeat_choice repeat_choice_of(const struct repeat *repeat,
                                    struct date start);

#endif
