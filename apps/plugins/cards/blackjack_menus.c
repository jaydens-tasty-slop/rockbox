/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The menu of blackjack, its options and its records. */
#include "blackjack.h"
#include "card_art.h"
#include "card_options.h"
#include "card_records.h"

/* ---- options ---- */

static const ui_text_id dealer_choices[] = { CARDS_STANDS, CARDS_HITS };
static const ui_text_id advice_choices[] = {
    CARDS_ADVICE_OFF, CARDS_ADVICE_SHOWN, CARDS_ADVICE_MISTAKES,
};

enum { OPTION_ADVICE, OPTION_DECKS, OPTION_SOFT_17, OPTION_DOUBLE };

static const struct card_option options[] = {
    [OPTION_ADVICE] = { CARDS_ADVICE, advice_choices, NULL,
                        ARRAYLEN(advice_choices), &blackjack.settings.advice },
    [OPTION_DECKS] = { CARDS_DECKS, NULL, blackjack_deck_counts,
                       BLACKJACK_DECK_CHOICES, &blackjack.settings.decks },
    [OPTION_SOFT_17] = { CARDS_SOFT_17, dealer_choices, NULL,
                         ARRAYLEN(dealer_choices),
                         &blackjack.settings.dealer_hits_soft_17 },
    [OPTION_DOUBLE] = { CARDS_DOUBLE_AFTER_SPLIT, NULL, NULL, 0,
                        &blackjack.settings.double_after_split },
};

/* The table takes the rules up before the next round */
static void option_changed(int index)
{
    if (index != OPTION_ADVICE && blackjack.game.phase != BJ_BETTING)
        ui_toast(ui_tr(CARDS_NEXT_ROUND));
}

static const struct card_options blackjack_options = {
    .options = options, .count = ARRAYLEN(options), .changed = option_changed,
};

/* ---- records ---- */

#define RECORDS 6

static void records_draw(void)
{
    const struct blackjack_record *record = &blackjack.record;
    struct card_record list[RECORDS];
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(CARDS_RECORDS), false);
    rect_cut_bottom(&area, ui_metrics.gap);
    card_record_number(&list[0], ui_tr(CARDS_HANDS), record->hands);
    card_record_percent(&list[1], ui_tr(CARDS_WON_SHARE), record->won,
                        record->hands);
    card_record_number(&list[2], ui_tr(CARDS_BLACKJACKS),
                       record->blackjacks);
    card_record_best(&list[3], ui_tr(CARDS_MAX_CHIPS), record->most_chips);
    card_record_best(&list[4], ui_tr(CARDS_BEST_WIN), record->biggest_win);
    card_record_percent(&list[5], ui_tr(CARDS_STRATEGY),
                        record->by_strategy, record->decisions);
    card_records_draw(area, list, RECORDS, 1);
}

static const struct ui_screen records_screen = {
    .name = "records", .draw = records_draw, .event = card_records_event,
};

/* ---- the menu ---- */

void blackjack_open_menu(void)
{
    enum { MENU_RECORDS, MENU_OPTIONS };
    const char *const entries[] = {
        [MENU_RECORDS] = ui_tr(CARDS_RECORDS),
        [MENU_OPTIONS] = ui_tr(CARDS_OPTIONS),
    };
    const struct ui_app_menu menu = {
        .title = ui_tr(CARDS_BLACKJACK), .entries = entries,
        .count = ARRAYLEN(entries), .help = ui_tr(CARDS_BLACKJACK_HELP),
    };

    int chosen = ui_app_menu(&menu);
    card_art_mix_colors();              /* the appearance may be another */
    switch (chosen) {
    case MENU_RECORDS:
        ui_push(&records_screen);
        break;
    case MENU_OPTIONS:
        card_options_open(&blackjack_options);
        break;
    default:
        break;
    }
}
