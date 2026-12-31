/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "score_darts.h"

/* In the log: no dart, the next leg begins */
#define MARK_NEXT_LEG 0xff

bool dart_is_possible(dart thrown)
{
    int times = dart_times(thrown), number = dart_number(thrown);

    if (times < 1 || times > 3)
        return false;
    return number == BULL ? times < 3 : number <= 20;
}

/* ---- visits ---- */

int visit_points(const struct visit *visit)
{
    int points = 0;

    if (visit_is_bust(visit))
        return 0;
    for (int i = 0; i < visit->count; i++)
        points += dart_value(visit->darts[i]);
    return points;
}

bool visit_is_bust(const struct visit *visit)
{
    return visit->result == VISIT_TOO_MUCH ||
           visit->result == VISIT_ONE_LEFT ||
           visit->result == VISIT_NO_DOUBLE;
}

int darts_average(const struct darts_player *player)
{
    return player->darts ? player->points * 30 / player->darts : 0;
}

/* ---- the table, one dart further ---- */

static enum visit_result result_of(const struct darts_rules *rules, int left,
                                   dart thrown)
{
    int after = left - dart_value(thrown);

    if (after < 0)
        return VISIT_TOO_MUCH;
    if (after == 0)
        return rules->any_checkout || dart_times(thrown) == 2
               ? VISIT_WINS_LEG : VISIT_NO_DOUBLE;
    if (after == 1 && !rules->any_checkout)
        return VISIT_ONE_LEFT;          /* no double is 1 */
    return VISIT_COUNTS;
}

static void start_visit(struct darts_table *table, int player)
{
    memset(&table->now, 0, sizeof(table->now));
    table->now.player = player;
}

/* A bust costs all three darts, thrown or not, as is usual for averages */
static void end_visit(const struct darts_rules *rules,
                      struct darts_table *table)
{
    struct visit *visit = &table->now;
    struct darts_player *player = &table->players[visit->player];
    int points;

    if (visit_is_bust(visit))
        for (int i = 0; i < visit->count - 1; i++)      /* the last one was */
            player->left += dart_value(visit->darts[i]);        /* not taken */
    points = visit_points(visit);
    player->points += points;
    player->darts += visit_is_bust(visit) ? DARTS_A_VISIT : visit->count;
    if (points > player->best_visit)
        player->best_visit = points;
    if (visit->result == VISIT_WINS_LEG &&
        ++player->legs == rules->legs_to_win)
        visit->result = VISIT_WINS_MATCH;
    table->last = *visit;
}

static bool wins(const struct visit *visit)
{
    return visit->result == VISIT_WINS_LEG ||
           visit->result == VISIT_WINS_MATCH;
}

static void throw_dart(const struct darts_rules *rules,
                       struct darts_table *table, dart thrown)
{
    struct visit *visit = &table->now;
    struct darts_player *player = &table->players[visit->player];
    enum visit_result result = result_of(rules, player->left, thrown);

    visit->darts[visit->count++] = thrown;
    if (result == VISIT_COUNTS || result == VISIT_WINS_LEG)
        player->left -= dart_value(thrown);
    if (result == VISIT_COUNTS && visit->count < DARTS_A_VISIT)
        return;
    visit->result = result;
    end_visit(rules, table);
    if (!wins(visit))
        start_visit(table, (visit->player + 1) % rules->players);
}

static void start_leg(const struct darts_rules *rules,
                      struct darts_table *table, int leg)
{
    table->leg = leg;
    for (int i = 0; i < rules->players; i++)
        table->players[i].left = rules->start;
    start_visit(table, leg % rules->players);
}

static void replay(const struct darts_rules *rules, struct darts_table *table,
                   const dart *log, int count)
{
    for (int i = 0; i < count; i++) {
        if (log[i] == MARK_NEXT_LEG)
            start_leg(rules, table, table->leg + 1);
        else
            throw_dart(rules, table, log[i]);
    }
}

/* ---- the match ---- */

void darts_start(struct darts_match *match, struct darts_rules rules)
{
    memset(match, 0, sizeof(*match));
    match->rules = rules;
    start_leg(&match->rules, &match->oldest, 0);
    match->table = match->oldest;
}

bool darts_leg_is_over(const struct darts_match *match)
{
    return wins(&match->table.now);
}

bool darts_match_is_over(const struct darts_match *match)
{
    return match->table.now.result == VISIT_WINS_MATCH;
}

/* The first half of a full log can't be taken back any more */
static void note(struct darts_match *match, dart entry)
{
    enum { HALF = MAX_DARTS_LOG / 2 };

    if (match->log_count == MAX_DARTS_LOG) {
        replay(&match->rules, &match->oldest, match->log, HALF);
        memmove(match->log, match->log + HALF, HALF);
        match->log_count = HALF;
    }
    match->log[match->log_count++] = entry;
    replay(&match->rules, &match->table, &entry, 1);
}

bool darts_throw(struct darts_match *match, dart thrown)
{
    if (!dart_is_possible(thrown) || darts_leg_is_over(match))
        return false;
    note(match, thrown);
    return true;
}

void darts_next_leg(struct darts_match *match)
{
    if (darts_leg_is_over(match) && !darts_match_is_over(match))
        note(match, MARK_NEXT_LEG);
}

static void work_out_table(struct darts_match *match)
{
    match->table = match->oldest;
    replay(&match->rules, &match->table, match->log, match->log_count);
}

bool darts_undo(struct darts_match *match)
{
    if (match->log_count == 0)
        return false;
    /* the mark of a leg goes with the dart before it */
    if (match->log[--match->log_count] == MARK_NEXT_LEG && match->log_count)
        match->log_count--;
    work_out_table(match);
    return true;
}

/* ---- from a file ---- */

static bool log_is_good(const struct darts_match *match)
{
    if (match->log_count > MAX_DARTS_LOG)
        return false;
    for (int i = 0; i < match->log_count; i++)
        if (match->log[i] != MARK_NEXT_LEG && !dart_is_possible(match->log[i]))
            return false;
    return true;
}

static bool table_is_good(const struct darts_match *match,
                          const struct darts_table *table)
{
    return table->now.player < match->rules.players &&
           table->now.count < DARTS_A_VISIT + wins(&table->now) &&
           table->last.player < match->rules.players &&
           table->last.count <= DARTS_A_VISIT;
}

bool darts_restore(struct darts_match *match)
{
    const struct darts_rules *rules = &match->rules;

    if (rules->players < 1 || rules->players > MAX_PLAYERS ||
        rules->start < 101 || rules->start > 1001 ||
        rules->legs_to_win < 1 || rules->legs_to_win > MOST_LEGS ||
        !log_is_good(match) || !table_is_good(match, &match->oldest))
        return false;
    work_out_table(match);
    return true;
}
