/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Checks the rules of darts, the checkouts and the plain scoreboard on the
 * PC. With an argument it prints the checkouts, to read them over. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../score_checkout.h"
#include "../score_darts.h"
#include "../score_game.h"

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("line %d: %s\n", __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

static struct darts_match match;
static struct game game;

/* ---- darts ---- */

static void throw_all(const dart *darts, int count)
{
    for (int i = 0; i < count; i++)
        CHECK(darts_throw(&match, darts[i]));
}
#define THROW(...) \
    throw_all((const dart[]){ __VA_ARGS__ }, \
              sizeof((const dart[]){ __VA_ARGS__ }))
#define T20 DART(3, 20)
#define LEFT(player) match.table.players[player].left

static void check_a_leg(void)
{
    darts_start(&match, (struct darts_rules){ 301, 2, 2, 0 });
    THROW(T20, T20);
    CHECK(LEFT(0) == 181 && match.table.now.player == 0);
    CHECK(match.table.players[0].darts == 0);   /* whole visits only */
    THROW(T20);
    CHECK(LEFT(0) == 121 && match.table.now.player == 1);
    CHECK(darts_average(&match.table.players[0]) == 1800);
    THROW(DART_MISS, DART_MISS, DART(1, 5));
    CHECK(LEFT(1) == 296 && match.table.now.player == 0);

    THROW(T20, DART(1, 11), DART(2, 25));       /* 121: out on the bull */
    CHECK(darts_leg_is_over(&match) && !darts_match_is_over(&match));
    CHECK(match.table.players[0].legs == 1 && LEFT(0) == 0);
    CHECK(!darts_throw(&match, T20));

    darts_next_leg(&match);
    CHECK(match.table.now.player == 1 && LEFT(0) == 301 && LEFT(1) == 301);
    CHECK(darts_undo(&match));                  /* back before the bull */
    CHECK(LEFT(0) == 50 && match.table.now.count == 2);
    CHECK(match.table.players[0].legs == 0);
}

/* Each kind of bust gives the visit back, and so does an undo of it */
static void check_busts(void)
{
    static const struct { dart last; enum visit_result result; } busts[] = {
        { DART(3, 20), VISIT_TOO_MUCH }, { DART(1, 20), VISIT_NO_DOUBLE },
        { DART(1, 19), VISIT_ONE_LEFT },
    };

    for (int i = 0; i < 3; i++) {
        darts_start(&match, (struct darts_rules){ 101, 2, 1, 0 });
        THROW(DART(1, 1), DART_MISS, DART_MISS);        /* 100 left */
        THROW(DART_MISS, DART_MISS, DART_MISS);
        THROW(T20, DART(1, 20), busts[i].last);         /* 20 left, then */
        CHECK(match.table.last.result == busts[i].result);
        CHECK(visit_is_bust(&match.table.last));
        CHECK(LEFT(0) == 100 && match.table.now.player == 1);
        CHECK(match.table.players[0].darts == 6);
        CHECK(match.table.players[0].points == 1);
        darts_undo(&match);
        CHECK(LEFT(0) == 20 && match.table.now.player == 0);
        CHECK(match.table.now.count == 2);
    }
    darts_start(&match, (struct darts_rules){ 101, 1, 1, 1 });
    THROW(T20, DART(1, 20), DART(1, 20), DART(1, 1));   /* straight out */
    CHECK(darts_match_is_over(&match));
}

static dart any_dart(void)
{
    dart thrown = DART(rand() % 3 + 1, rand() % 22);

    if (dart_number(thrown) == 21)
        thrown = DART(dart_times(thrown), BULL);
    return dart_is_possible(thrown) ? thrown : DART(2, BULL);
}

/* Undo gives exactly the table that was there before each dart, over legs
 * and a log that has been full */
static void check_undo(void)
{
    enum { STEPS = 5000, KEPT = MAX_DARTS_LOG / 2 };
    static struct darts_table before[STEPS];
    int steps = 0;

    darts_start(&match, (struct darts_rules){ 301, 3, 9, 1 });
    while (steps < STEPS) {
        if (darts_match_is_over(&match))
            break;
        if (darts_leg_is_over(&match)) {
            darts_next_leg(&match);
            continue;
        }
        before[steps++] = match.table;
        CHECK(darts_throw(&match, steps % 4 ? DART_MISS : any_dart()));
        for (int i = 0; i < 3; i++)
            CHECK(LEFT(i) >= 0 && LEFT(i) <= 301);
    }
    CHECK(steps > MAX_DARTS_LOG / 4);
    for (int undone = 0; undone < KEPT && steps > 0; undone++) {
        if (!darts_undo(&match))
            break;
        steps--;
        /* a leg's first dart: the table before it is the last leg's end */
        if (!darts_leg_is_over(&match))
            CHECK(!memcmp(&match.table, &before[steps], sizeof(match.table)));
    }
    CHECK(darts_restore(&match));
}

/* ---- checkouts ---- */

static bool can_be_done(int left, int darts, bool any_checkout)
{
    if (left < 0 || darts == 0)
        return false;
    for (int number = 1; number <= BULL; number++)
        for (int times = 1; times <= 3; times++) {
            dart thrown = DART(times, number);
            int rest = left - dart_value(thrown);

            if (!dart_is_possible(thrown))
                continue;
            if (rest == 0 && (times == 2 || any_checkout))
                return true;
            if (rest > 0 && can_be_done(rest, darts - 1, any_checkout))
                return true;
        }
    return false;
}

static void check_route(int left, int darts, bool any_checkout)
{
    dart route[DARTS_A_VISIT];
    int count = checkout_find(left, darts, any_checkout, route), sum = 0;

    CHECK(count <= darts);
    CHECK((count > 0) == can_be_done(left, darts, any_checkout));
    for (int i = 0; i < count; i++) {
        CHECK(dart_is_possible(route[i]));
        sum += dart_value(route[i]);
    }
    if (count > 0) {
        CHECK(sum == left);
        CHECK(any_checkout || dart_times(route[count - 1]) == 2);
    }
}

static void check_checkouts(void)
{
    dart route[DARTS_A_VISIT];

    for (int left = 1; left <= 185; left++)
        for (int darts = 1; darts <= 3; darts++) {
            check_route(left, darts, false);
            check_route(left, darts, true);
        }
    CHECK(checkout_find(170, 3, false, route) == 3);
    CHECK(route[0] == T20 && route[1] == T20 && route[2] == DART(2, BULL));
    CHECK(checkout_find(169, 3, false, route) == 0);
    CHECK(checkout_find(40, 3, false, route) == 1 && route[0] == DART(2, 20));
    CHECK(checkout_find(501, 3, false, route) == 0);
}

static void print_checkouts(void)
{
    for (int left = 170; left > 1; left--) {
        dart route[DARTS_A_VISIT];
        int count = checkout_find(left, 3, false, route);

        printf("%3d ", left);
        for (int i = 0; i < count; i++)
            printf(" %s%d", &"  \0D\0T"[dart_times(route[i]) * 2 - 1 +
                   (dart_times(route[i]) == 1)], dart_number(route[i]));
        printf(left % 5 == 1 ? "\n" : "\t");
    }
}

/* ---- the plain scoreboard ---- */

static void check_game(void)
{
    game_start(&game, (struct game_rules){ 100, 3, 0 });
    CHECK(game_leaders(&game) == 0 && game.table.round == 1);
    game_add(&game, 1, 30);
    game_add(&game, 2, 30);
    CHECK(game_leaders(&game) == 6);
    game_next_round(&game);
    CHECK(game.table.round == 2 && game.table.this_round[1] == 0);
    game_add(&game, 0, -5);
    game_add(&game, 1, 70);
    CHECK(game_winners(&game) == 2);
    CHECK(!game_add(&game, 1, MAX_AMOUNT + 1));

    game.rules.lowest_wins = 1;
    CHECK(game_winners(&game) == 1 && game_leaders(&game) == 1);
    for (int i = 0; i < 5; i++)
        CHECK(game_undo(&game));
    CHECK(!game_undo(&game));
    CHECK(game.table.scores[1] == 0 && game.table.round == 1);
}

static void check_long_game(void)
{
    int sums[4] = { 0 }, rounds = 1;

    game_start(&game, (struct game_rules){ 0, 4, 0 });
    for (int i = 0; i < 1500; i++) {
        int player = rand() % 5, amount = rand() % 41 - 20;

        if (player == 4 && game_next_round(&game))
            rounds++;
        else if (player < 4 && game_add(&game, player, amount))
            sums[player] += amount;
    }
    CHECK(!memcmp(sums, game.table.scores, sizeof(sums)));
    CHECK(game.table.round == rounds);
    CHECK(game_restore(&game));
    CHECK(!memcmp(sums, game.table.scores, sizeof(sums)));
    for (int i = 0; i < MAX_STEPS / 2; i++)
        CHECK(game_undo(&game));
}

/* Rubbish from a file is refused, or at least does no harm */
static void check_rubbish(void)
{
    int accepted = 0;

    for (int i = 0; i < 3000; i++) {
        darts_start(&match, (struct darts_rules){ 501, 2, 3, 0 });
        THROW(T20, T20, T20, T20);
        game_start(&game, (struct game_rules){ 50, 2, 0 });
        game_add(&game, 0, 5);
        for (int k = 0; k < 6; k++) {
            ((uint8_t *)&match)[rand() % 200] = rand();
            ((uint8_t *)&game)[rand() % 140] = rand();
        }
        match.log_count = rand() % (MAX_DARTS_LOG + 20);
        accepted += darts_restore(&match) + game_restore(&game);
    }
    printf("rubbish: %d of 6000 could be read\n", accepted);
}

int main(int count, char **arguments)
{
    (void)arguments;
    if (count > 1) {
        print_checkouts();
        return 0;
    }
    check_a_leg();
    check_busts();
    check_undo();
    check_checkouts();
    check_game();
    check_long_game();
    check_rubbish();
    printf("scoreboard: all good\n");
    return 0;
}
