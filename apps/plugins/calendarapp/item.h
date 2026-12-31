/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An event as a file has it, whatever the kind of file. */
#ifndef CALENDAR_ITEM_H
#define CALENDAR_ITEM_H

#include "repeat.h"

/* Bytes, with the end */
#define TITLE_SIZE 128
#define PLACE_SIZE 80
#define ZONE_SIZE  32

#define MAX_EXCEPTIONS 64               /* of one event */

#define ALL_DAY -1

/* Days that can be browsed. Events may begin earlier, as birthdays do. */
#define FIRST_YEAR       1970
#define LAST_YEAR        2099
#define FIRST_DAY        0
#define LAST_DAY         47481          /* 31 December 2099 */
#define FIRST_EVENT_YEAR 1900

struct moment { int day, minute; };     /* minute of the day, or ALL_DAY */

enum time_basis {
    TIME_OF_USER,                         /* the user's */
    TIME_IN_ZONE,                    /* of the zone in `zone` */
    TIME_IN_UTC,                           /* and not converted */
};

/* What a file says about an event that this app can't show rightly */
enum item_problem {
    PROBLEM_RULE = 1,                   /* only the first day is shown */
    PROBLEM_DATES = 2,                  /* added dates or exceptions are
                                         * missing */
};

struct item {
    char title[TITLE_SIZE];
    char place[PLACE_SIZE];
    char zone[ZONE_SIZE];
    bool title_was_cut;
    struct moment start;
    struct moment end;                  /* the last day itself if ALL_DAY;
                                         * end.day NO_DAY: not known */
    uint8_t time_basis, problems;
    bool is_birthday, year_is_unknown;
    bool counts_years;                  /* "36 years" */
    bool is_cancelled;
    bool has_more;                      /* parts that an edit would lose */

    struct repeat repeat;
    int last_start;                     /* the last day it may begin again;
                                         * NO_DAY: it goes on for ever */
    int exception_count;
    int exceptions[MAX_EXCEPTIONS];     /* days it is not on */

    /* For an event that is changed on one of its days: the day */
    int replaces_day;                   /* or NO_DAY */
    uint32_t uid_hash;

    uint32_t offset, size;              /* where it is in the file */
};

/* Empty, once, all day, on no day */
void item_clear(struct item *item);

/* Copy text of `length` bytes: control characters become spaces, and what
 * doesn't fit is cut at a whole character. true: all of it fits. */
bool copy_text(char *to, int size, const char *from, int length);

/* The number that `count` digits at `text` say; -1: not all are digits */
int read_digits(const char *text, int count);

#endif
