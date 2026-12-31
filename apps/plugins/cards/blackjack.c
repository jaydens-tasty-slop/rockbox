/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Blackjack: the start, the end, and what is kept. */
#include "blackjack.h"
#include "card_save.h"
#include "lib/highscore.h"
#include "plugintexts/cards_english.h"

#define SAVE_FILE       PLUGIN_DATA_DIR "/blackjack.dat"
#define SAVE_VERSION    1
#define OLD_SCORES      PLUGIN_GAMES_DATA_DIR "/blackjack.score"

struct blackjack_save blackjack;

const uint8_t blackjack_deck_counts[BLACKJACK_DECK_CHOICES] = { 1, 2, 4, 6, 8 };

struct bj_rules blackjack_chosen_rules(void)
{
    const struct blackjack_settings *settings = &blackjack.settings;

    return (struct bj_rules){
        .decks = blackjack_deck_counts[settings->decks],
        .dealer_hits_soft_17 = settings->dealer_hits_soft_17,
        .double_after_split = settings->double_after_split,
    };
}

/* ---- records ---- */

void blackjack_count_decision(bool by_strategy)
{
    blackjack.record.decisions++;
    blackjack.record.by_strategy += by_strategy;
}

void blackjack_count_round(void)
{
    struct blackjack_record *record = &blackjack.record;
    const struct blackjack *game = &blackjack.game;

    for (int i = 0; i < game->hand_count; i++) {
        int result = game->hands[i].result;

        record->hands++;
        record->won += result == BJ_WON || result == BJ_BLACKJACK;
        record->pushed += result == BJ_PUSH;
        record->blackjacks += result == BJ_BLACKJACK;
    }
    record->most_chips = MAX(record->most_chips, (uint32_t)game->chips);
    if (game->won > 0)
        record->biggest_win = MAX(record->biggest_win, (uint32_t)game->won);
}

/* ---- the file ---- */

static void set_defaults(void)
{
    struct bj_rules rules;

    memset(&blackjack, 0, sizeof(blackjack));
    blackjack.settings = (struct blackjack_settings){
        .decks = 3, .double_after_split = true, .advice = ADVICE_OFF,
    };
    blackjack.bet = 5 * BET_MIN;
    rules = blackjack_chosen_rules();
    bj_start(&blackjack.game, &rules, *rb->current_tick);
}

/* The best of the Blackjack before this one, which began with 1000 too and
 * kept what one had at the end as "MONEY:-1:". 0 without its file. */
static uint32_t old_most_chips(void)
{
    struct highscore scores[5];
    int most = 0;

    highscore_load(OLD_SCORES, scores, ARRAYLEN(scores));
    for (unsigned i = 0; i < ARRAYLEN(scores); i++)
        if (scores[i].level == -1)
            most = MAX(most, scores[i].score);
    return most;
}

static void load(void)
{
    if (!card_save_read(SAVE_FILE, SAVE_VERSION, &blackjack,
                        sizeof(blackjack)) ||
        blackjack.settings.decks >= BLACKJACK_DECK_CHOICES ||
        !bj_is_valid(&blackjack.game)) {
        set_defaults();
        /* now, as card_save_read() may have made the file from its copy */
        if (!rb->file_exists(SAVE_FILE))
            blackjack.record.most_chips = old_most_chips();
    }
    /* the same shoe, but another order after the next shuffle */
    blackjack.game.random ^= *rb->current_tick;
}

static void save(enum plugin_status status)
{
    bool may_speak = status != PLUGIN_USB_CONNECTED &&
                     status != PLUGIN_POWEROFF;

    if (!card_save_write(SAVE_VERSION) && may_speak && !card_save_is_unread())
        rb->splash(3 * HZ, ui_tr(CARDS_NOT_SAVED));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "blackjack", .first = &blackjack_table_screen, .leave = save,
        .texts = &cards_texts,
    };

    (void)parameter;
    load();
    ui_texts_load(app.texts);
    if (card_save_is_unread())
        rb->splash(3 * HZ, ui_tr(CARDS_UNREAD));
    return ui_run(&app);
}
