/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A match of darts: 301, 501 or 701 down to nothing. Plain C.
 *
 * What is kept is the list of darts. The table (who has how much left) is
 * worked out from it, so that every dart can be taken back. */
#ifndef SCORE_DARTS_H
#define SCORE_DARTS_H

#include <stdbool.h>
#include <stdint.h>

#define MAX_PLAYERS     8
#define DARTS_A_VISIT   3
#define MOST_LEGS       9
#define BULL            25
#define MAX_DARTS_LOG   2048

/* A dart: how many times the number counts, and the number: 1 to 20, BULL,
 * or 0 for a miss */
typedef uint8_t dart;
#define DART(times, number) ((dart)((times) << 5 | (number)))
#define DART_MISS           DART(1, 0)
static inline int dart_times(dart thrown)  { return thrown >> 5; }
static inline int dart_number(dart thrown) { return thrown & 31; }
static inline int dart_value(dart thrown)
{
    return dart_times(thrown) * dart_number(thrown);
}
/* There is no treble bull */
bool dart_is_possible(dart thrown);

/* The layout of these is the file's */
struct darts_rules {
    uint16_t start;             /* 301, 501, 701 */
    uint8_t players;
    uint8_t legs_to_win;
    uint8_t any_checkout;       /* else the last dart is a double */
};

enum visit_result {
    VISIT_NONE,                 /* nobody has thrown yet */
    VISIT_COUNTS,
    VISIT_TOO_MUCH,             /* these three: bust, nothing counts */
    VISIT_ONE_LEFT,
    VISIT_NO_DOUBLE,
    VISIT_WINS_LEG,
    VISIT_WINS_MATCH,
};

struct darts_player {
    int16_t left;
    uint8_t legs;
    uint8_t best_visit;
    int32_t points, darts;      /* of the match, whole visits only */
};

struct visit {
    uint8_t player, count, result;      /* enum visit_result, at its end */
    dart darts[DARTS_A_VISIT];
};

struct darts_table {
    struct darts_player players[MAX_PLAYERS];
    struct visit now;           /* `result` is VISIT_NONE until its end */
    struct visit last;
    uint8_t leg;                /* 0 is the first */
};

struct darts_match {
    struct darts_rules rules;
    struct darts_table table;
    struct darts_table oldest;  /* before the first dart of the log */
    uint16_t log_count;
    dart log[MAX_DARTS_LOG];    /* and marks for the next leg */
};

void darts_start(struct darts_match *match, struct darts_rules rules);
/* false: there is no such dart, or the leg is over */
bool darts_throw(struct darts_match *match, dart thrown);
bool darts_leg_is_over(const struct darts_match *match);
bool darts_match_is_over(const struct darts_match *match);
/* After a leg: the next player begins */
void darts_next_leg(struct darts_match *match);
/* The last dart, whoever threw it. false: there is none */
bool darts_undo(struct darts_match *match);

int visit_points(const struct visit *visit);
bool visit_is_bust(const struct visit *visit);
/* Points for three darts, in tenths */
int darts_average(const struct darts_player *player);

/* For a match from a file: checks it, and works the table out again */
bool darts_restore(struct darts_match *match);

#endif
