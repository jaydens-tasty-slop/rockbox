/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "score_game.h"

static void take_step(struct game_table *table, struct step step)
{
    if (step.player == NEXT_ROUND) {
        table->round++;
        memset(table->this_round, 0, sizeof(table->this_round));
        return;
    }
    table->scores[step.player] += step.amount;
    table->this_round[step.player] += step.amount;
}

void game_start(struct game *game, struct game_rules rules)
{
    memset(game, 0, sizeof(*game));
    game->rules = rules;
    game->oldest.round = 1;
    game->table = game->oldest;
}

/* The first half of a full list can't be taken back any more */
static void note(struct game *game, struct step step)
{
    enum { HALF = MAX_STEPS / 2 };

    if (game->step_count == MAX_STEPS) {
        game->oldest = game_table_at(game, HALF - 1);
        memmove(game->steps, game->steps + HALF,
                HALF * sizeof(game->steps[0]));
        game->step_count = HALF;
    }
    game->steps[game->step_count++] = step;
    take_step(&game->table, step);
}

bool game_add(struct game *game, int player, int amount)
{
    int score = game->table.scores[player] + amount;

    if (amount < -MAX_AMOUNT || amount > MAX_AMOUNT ||
        score < -MAX_SCORE || score > MAX_SCORE)
        return false;
    note(game, (struct step){ amount, player });
    return true;
}

bool game_next_round(struct game *game)
{
    if (game->table.round == LAST_ROUND)
        return false;
    note(game, (struct step){ 0, NEXT_ROUND });
    return true;
}

struct game_table game_table_at(const struct game *game, int index)
{
    struct game_table table = game->oldest;

    for (int i = 0; i <= index; i++)
        take_step(&table, game->steps[i]);
    return table;
}

bool game_undo(struct game *game)
{
    if (game->step_count == 0)
        return false;
    game->step_count--;
    game->table = game_table_at(game, game->step_count - 1);
    return true;
}

/* ---- who leads ---- */

static int best_score(const struct game *game)
{
    int best = game->table.scores[0];

    for (int i = 1; i < game->rules.players; i++) {
        int score = game->table.scores[i];
        if (game->rules.lowest_wins ? score < best : score > best)
            best = score;
    }
    return best;
}

unsigned game_leaders(const struct game *game)
{
    unsigned leaders = 0, all = (1u << game->rules.players) - 1;
    int best = best_score(game);

    for (int i = 0; i < game->rules.players; i++)
        if (game->table.scores[i] == best)
            leaders |= 1u << i;
    return leaders == all ? 0 : leaders;
}

unsigned game_winners(const struct game *game)
{
    bool is_reached = false;

    for (int i = 0; i < game->rules.players; i++)
        is_reached |= game->table.scores[i] >= game->rules.target;
    return game->rules.target && is_reached ? game_leaders(game) : 0;
}

/* ---- from a file ---- */

bool game_restore(struct game *game)
{
    if (game->rules.players < 1 || game->rules.players > MAX_PLAYERS ||
        game->rules.target < 0 || game->step_count > MAX_STEPS)
        return false;
    for (int i = 0; i < game->step_count; i++)
        if (game->steps[i].player >= game->rules.players &&
            game->steps[i].player != NEXT_ROUND)
            return false;
    game->table = game_table_at(game, game->step_count - 1);
    return true;
}
