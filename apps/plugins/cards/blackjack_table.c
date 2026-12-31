/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The blackjack table: the dealer's hand, the player's, and the buttons for
 * what can be done now. */
#include "blackjack.h"
#include "blackjack_strategy.h"
#include "card_table.h"

enum {
    ID_ACTIONS = 1,                     /* one for each bj_action */
    ID_DEAL = ID_ACTIONS + BJ_ACTIONS,
    ID_BET_LESS, ID_BET_MORE, ID_REFILL,
    ID_INSURANCE_NO, ID_INSURANCE_YES,
};

/* The cards on the table as pieces */
enum { DEALER_PIECES = 0, PLAYER_PIECES = HAND_CARDS_MAX };

#define DEAL_TICKS      (HZ / 7)        /* from one card to the next */
#define DEALER_TICKS    (HZ * 2 / 5)
#define CARD_WIDTH_MAX  (UI_SMALL ? 36 : 46)

CARD_ART_ROOM(CARD_WIDTH_MAX);

/* Where things are, worked out when the screen opens */
static struct {
    struct rect dealer, player;         /* the cards of each */
    struct rect dealer_side, player_side;       /* what they count */
    struct rect upper, lower;           /* rows of buttons */
} place;

static const ui_text_id action_labels[BJ_ACTIONS] = {
    [BJ_HIT] = CARDS_HIT, [BJ_STAND] = CARDS_STAND,
    [BJ_DOUBLE] = CARDS_DOUBLE, [BJ_SPLIT] = CARDS_SPLIT,
};

static const struct bj_hand *active_hand(void)
{
    return &blackjack.game.hands[blackjack.game.active];
}

/* ---- layout ---- */

static void fit_table(void)
{
    struct rect area = ui_screen_area();
    int side_width = UI_SMALL ? 34 : 56, card_width;

    rect_cut_top(&area, ui_metrics.header + (UI_SMALL ? 1 : ui_metrics.gap));
    rect_cut_bottom(&area, UI_SMALL ? 1 : ui_metrics.gap / 2);
    place.lower = ui_cut_buttons(&area);
    rect_cut_bottom(&area, UI_SMALL ? 2 : ui_metrics.gap);
    place.upper = ui_cut_buttons(&area);
    rect_cut_bottom(&area, UI_SMALL ? 2 : ui_metrics.gap);

    place.dealer = rect_row(area, 0, 2, UI_SMALL ? 2 : ui_metrics.gap);
    place.player = rect_row(area, 1, 2, UI_SMALL ? 2 : ui_metrics.gap);
    card_width = MIN(place.dealer.h * 5 / 7, CARD_WIDTH_MAX);
    place.dealer_side = rect_cut_right(&place.dealer, side_width);
    place.player_side = rect_cut_right(&place.player, side_width);
    card_table_init(card_width, card_width * 7 / 5);
}

/* The cards of a hand overlap, more so when there are many */
static void put_hand(struct rect area, const struct bj_hand *hand,
                     int first_piece, bool second_hidden)
{
    struct rect card = card_table_card_size();
    int step = card_index_width() + 1;

    if (hand->count > 1)
        step = MIN(step, (area.w - card.w) / (hand->count - 1));
    for (int i = 0; i < hand->count; i++)
        card_table_put(first_piece + i, hand->cards[i], area.x + i * step,
                       rect_mid_y(area) - card.h / 2,
                       !(second_hidden && i == 1));
}

/* ---- dealing ---- */

/* What was on the table before the last change */
static struct { int dealer_cards, player_cards, active, hand_count; } before;

/* The next card comes out of the shoe, beyond the top right corner */
static void deal_piece(int piece, int ticks)
{
    card_table_enter_from(piece, LCD_WIDTH, -card_table_card_size().h);
    card_table_delay(piece, ticks);
}

static void deal_first_cards(void)
{
    for (int i = 0; i < 2; i++) {
        deal_piece(PLAYER_PIECES + i, 2 * i * DEAL_TICKS);
        deal_piece(DEALER_PIECES + i, (2 * i + 1) * DEAL_TICKS);
    }
}

/* The player's new card first, then the dealer turns the hidden one over and
 * draws */
static void deal_new_cards(void)
{
    const struct blackjack *game = &blackjack.game;
    int first_new = before.player_cards, ticks = 0;

    /* a hand made by a split had one card until now */
    if (before.hand_count != game->hand_count ||
        before.active != game->active)
        first_new = 1;
    for (int i = first_new; i < active_hand()->count; i++)
        deal_piece(PLAYER_PIECES + i, 0);
    if (game->phase != BJ_BETTING)
        return;
    if (active_hand()->count > first_new)
        ticks = DEALER_TICKS;
    card_table_delay(DEALER_PIECES + 1, ticks);
    for (int i = before.dealer_cards; i < game->dealer.count; i++)
        deal_piece(DEALER_PIECES + i, ticks += DEALER_TICKS);
}

static void lay_out(void)
{
    const struct blackjack *game = &blackjack.game;

    put_hand(place.dealer, &game->dealer, DEALER_PIECES,
             game->phase != BJ_BETTING);
    if (game->hand_count > 0)
        put_hand(place.player, active_hand(), PLAYER_PIECES, false);
    card_table_end();
    before.dealer_cards = game->dealer.count;
    before.player_cards = active_hand()->count;
    before.active = game->active;
    before.hand_count = game->hand_count;
}

static void focus_first_choice(void)
{
    static const int choices[] = {
        [BJ_BETTING] = ID_DEAL, [BJ_INSURANCE] = ID_INSURANCE_NO,
        [BJ_PLAYING] = ID_ACTIONS + BJ_HIT,
    };

    if (blackjack.game.phase == BJ_BETTING &&
        blackjack.game.chips < BET_MIN)
        ui_set_focus(ID_REFILL);
    else if (blackjack.game.phase == BJ_PLAYING &&
             blackjack.settings.advice == ADVICE_SHOWN)
        ui_set_focus(ID_ACTIONS + bj_advice(&blackjack.game));
    else
        ui_set_focus(choices[blackjack.game.phase]);
}

/* ---- playing ---- */

static void after_change(void)
{
    deal_new_cards();
    lay_out();
    if (blackjack.game.phase == BJ_BETTING)
        blackjack_count_round();
    focus_first_choice();
}

static void take_up_rules(void)
{
    struct bj_rules rules = blackjack_chosen_rules();
    bool untouched = blackjack.game.dealt == 0;

    /* when the player bets is the chance in a new shoe */
    if (untouched)
        blackjack.game.random ^= *rb->current_tick;
    if (untouched || memcmp(&rules, &blackjack.game.rules, sizeof(rules)))
        bj_set_rules(&blackjack.game, &rules);
}

static void deal(void)
{
    /* the first press ends the dealer's play, so that nobody misses it by
     * pressing once too often */
    if (card_table_is_moving()) {
        card_table_arrive();
        return;
    }
    take_up_rules();
    blackjack.bet = MIN(blackjack.bet, blackjack.game.chips / BET_MIN *
                                       BET_MIN);
    if (!bj_deal(&blackjack.game, blackjack.bet))
        return;
    ui_log("deal %ld", (long)blackjack.bet);
    if (blackjack.game.shuffled)
        ui_toast(ui_tr(CARDS_SHUFFLED));
    card_table_begin();
    deal_first_cards();
    lay_out();
    /* it can be over at once */
    if (blackjack.game.phase == BJ_BETTING)
        blackjack_count_round();
    focus_first_choice();
}

static void insure(bool yes)
{
    card_table_begin();
    bj_insure(&blackjack.game, yes);
    after_change();
}

static void check_decision(enum bj_action action)
{
    enum bj_action best = bj_advice(&blackjack.game);
    char text[64];

    blackjack_count_decision(action == best);
    if (action == best ||
        blackjack.settings.advice != ADVICE_AFTER_MISTAKES)
        return;
    rb->snprintf(text, sizeof(text), ui_tr(CARDS_BETTER),
                 ui_tr(action_labels[best]));
    ui_toast(text);
}

/* The table shows one hand at a time: say how the last one ended */
static void announce_hand(int index)
{
    char text[48], which[4], count[4];
    bool soft;
    int total = bj_total(&blackjack.game.hands[index], &soft);

    rb->snprintf(which, sizeof(which), "%d", index + 1);
    rb->snprintf(count, sizeof(count), "%d", total);
    ui_format(text, sizeof(text), ui_tr(total > 21 ? CARDS_HAND_BUST
                                                   : CARDS_HAND_ENDED),
              which, count);
    ui_toast(text);
}

static void act(enum bj_action action)
{
    int hand = blackjack.game.active;

    if (!bj_can(&blackjack.game, action))
        return;
    ui_log("action %d", action);
    check_decision(action);
    card_table_begin();
    bj_act(&blackjack.game, action);
    if (blackjack.game.active != hand)
        announce_hand(hand);
    after_change();
}

/* ---- the bet ---- */

static const int bets[] = {
    10, 20, 30, 40, 50, 70, 100, 150, 200, 300, 500, 700, 1000, 2000, 5000,
};

/* To the next step up or down that there are chips for */
static void change_bet(int direction)
{
    int bet = blackjack.bet;

    for (int i = 0; i < (int)ARRAYLEN(bets); i++) {
        int step = direction > 0 ? i : (int)ARRAYLEN(bets) - 1 - i;
        if ((bets[step] - bet) * direction > 0) {
            bet = bets[step];
            break;
        }
    }
    if (bet <= blackjack.game.chips)
        blackjack.bet = bet;
}

/* ---- events ---- */

static void activate(int id)
{
    switch (id) {
    case ID_DEAL:
        deal();
        break;
    case ID_BET_LESS:
        change_bet(-1);
        break;
    case ID_BET_MORE:
        change_bet(1);
        break;
    case ID_REFILL:
        bj_refill(&blackjack.game);
        blackjack.bet = 5 * BET_MIN;
        focus_first_choice();
        break;
    case ID_INSURANCE_NO:
    case ID_INSURANCE_YES:
        insure(id == ID_INSURANCE_YES);
        break;
    default:
        act(id - ID_ACTIONS);
        break;
    }
}

static bool table_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        blackjack_open_menu();
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        if (blackjack.game.phase != BJ_BETTING)
            return false;
        change_bet(event->type == UI_KEY_UP ? 1 : -1);
        return true;
    default:
        return false;
    }
}

/* ---- drawing: what the hands count ---- */

/* The total of the cards that have arrived and lie face up; "7/17" with an
 * ace that may count either way */
static void format_total(char *text, size_t size, const struct bj_hand *hand,
                         int first_piece, bool second_hidden)
{
    struct bj_hand seen = { .count = 0 };
    bool soft;
    int total;

    for (int i = 0; i < hand->count; i++)
        if (card_table_has_arrived(first_piece + i) &&
            !(second_hidden && i == 1))
            seen.cards[seen.count++] = hand->cards[i];
    total = bj_total(&seen, &soft);
    if (seen.count == 0)
        text[0] = '\0';
    else if (soft && total < 21 && blackjack.game.phase != BJ_BETTING)
        rb->snprintf(text, size, "%d/%d", total - 10, total);
    else
        rb->snprintf(text, size, "%d", total);
}

#define LOWEST_TOTAL 18

/* A label over a large total, or `shorter` where it doesn't fit. Two rows of buttons for a finger may leave the
 * hand less height: then a lower total, or the total alone. */
static void draw_side(struct rect r, const char *label, const char *shorter,
                      const char *total, ui_color color)
{
    int height = ui_digits_fit(r.w, UI_SMALL ? 18 : 30, total);

    if (ui_is_short_of_room() && r.h - ui_metrics.text < height) {
        height = MIN(height, r.h - ui_metrics.text - 2);
        if (height < LOWEST_TOTAL) {
            height = ui_digits_fit(r.w, r.h * 2 / 3, total);
            ui_digits(rect_centered(r, r.w, height), total, color, UI_RIGHT);
            return;
        }
        r = rect_centered(r, r.w, r.h - 2);
    } else
        r = rect_centered(r, r.w, ui_metrics.text + height + ui_metrics.gap);
    if (ui_text_least_width(label) > r.w && !(UI_SPEECH && ui_speech_reads()))
        label = shorter;
    ui_text(rect_cut_top(&r, ui_metrics.text), label, ui_colors.text_dim,
            UI_RIGHT);
    ui_digits(rect_cut_bottom(&r, height), total, color, UI_RIGHT);
}

static ui_color result_color(enum bj_result result)
{
    return result == BJ_WON || result == BJ_BLACKJACK ? ui_colors.positive
         : result == BJ_LOST || result == BJ_BUST ? ui_colors.negative
         : ui_colors.text;
}

/* Lower than the font: drawn, and without the "=" there is no digit for */
static void write_split_total(struct rect line, const char *text,
                              ui_color color)
{
    char number[8];

    if (!ui_is_short_of_room() || line.h >= ui_metrics.text) {
        ui_text(line, text, color, UI_RIGHT);
        return;
    }
    rb->strlcpy(number, text, sizeof(number));
    if (rb->strchr(number, '='))
        *rb->strchr(number, '=') = ' ';
    ui_digits(rect_inset(line, 0, 1 + line.h / 8), number, color, UI_RIGHT);
}

/* After a split: a line for each hand, the one in play marked */
static void draw_split_hands(struct rect r)
{
    static const char marks[] = {
        [BJ_UNDECIDED] = ' ', [BJ_LOST] = '-', [BJ_BUST] = '-',
        [BJ_PUSH] = '=', [BJ_WON] = '+', [BJ_BLACKJACK] = '+',
    };
    const struct blackjack *game = &blackjack.game;
    bool playing = game->phase == BJ_PLAYING;

    for (int i = 0; i < game->hand_count; i++) {
        const struct bj_hand *hand = &game->hands[i];
        struct rect line = rect_row(r, i, ui_is_short_of_room()
                                       ? game->hand_count : HANDS_MAX, 1);
        bool active = playing && i == game->active, soft;
        char text[8];

        rb->snprintf(text, sizeof(text), "%d %c", bj_total(hand, &soft),
                     marks[playing ? BJ_UNDECIDED : hand->result]);
        if (active)
            ui_fill_round(line, line.h / 3, ui_colors.accent);
        write_split_total(rect_inset(line, 3, 0), text,
                          active ? ui_colors.on_accent
                          : result_color(playing ? BJ_UNDECIDED
                                                 : hand->result));
    }
}

static void draw_totals(void)
{
    const struct blackjack *game = &blackjack.game;
    char total[12], bet[32], chips[12];

    format_total(total, sizeof(total), &game->dealer, DEALER_PIECES,
                 game->phase != BJ_BETTING);
    if (UI_SPEECH && !card_table_is_moving())
        ui_say_changes(place.dealer_side);
    draw_side(place.dealer_side, ui_tr(CARDS_DEALER), "", total,
              ui_colors.text);
    if (game->hand_count > 1) {
        draw_split_hands(place.player_side);
        return;
    }
    format_total(total, sizeof(total), active_hand(), PLAYER_PIECES, false);
    rb->snprintf(chips, sizeof(chips), "%ld", (long)active_hand()->bet);
    rb->snprintf(bet, sizeof(bet), ui_tr(CARDS_BET), (long)active_hand()->bet);
    /* the total, not the bet above it again */
    if (UI_SPEECH && !card_table_is_moving())
        ui_say_changes(rect_row(place.player_side, 1, 2, 0));
    draw_side(place.player_side, bet, chips, total, ui_colors.text);
}

/* ---- drawing: the buttons ---- */

static void draw_action(struct rect r, enum bj_action action)
{
    bool best = blackjack.settings.advice == ADVICE_SHOWN &&
                bj_advice(&blackjack.game) == action;

    if (bj_can(&blackjack.game, action))
        ui_button(r, ui_tr(action_labels[action]),
                  best ? UI_PRIMARY : UI_SECONDARY, ID_ACTIONS + action);
}

static void draw_actions(void)
{
    int gap = ui_metrics.gap;

    draw_action(rect_column(place.upper, 0, 2, gap), BJ_DOUBLE);
    draw_action(rect_column(place.upper, 1, 2, gap), BJ_SPLIT);
    draw_action(rect_column(place.lower, 0, 2, gap), BJ_HIT);
    draw_action(rect_column(place.lower, 1, 2, gap), BJ_STAND);
}

static void draw_insurance(void)
{
    char question[48];

    rb->snprintf(question, sizeof(question), ui_tr(CARDS_INSURANCE),
                 (long)active_hand()->bet / 2);
    ui_say_changes(place.upper);
    ui_text(place.upper, question, ui_colors.text, UI_CENTER);
    ui_button(rect_column(place.lower, 0, 2, ui_metrics.gap),
              ui_tr(LANG_SET_BOOL_NO), UI_SECONDARY, ID_INSURANCE_NO);
    ui_button(rect_column(place.lower, 1, 2, ui_metrics.gap),
              ui_tr(LANG_SET_BOOL_YES), UI_SECONDARY, ID_INSURANCE_YES);
}

/* How the round went, once the dealer's last card lies there */
static void draw_result(void)
{
    static const ui_text_id names[] = {
        [BJ_LOST] = CARDS_DEALER_WINS, [BJ_BUST] = CARDS_BUST,
        [BJ_PUSH] = CARDS_PUSH, [BJ_WON] = CARDS_YOU_WIN,
        [BJ_BLACKJACK] = CARDS_A_BLACKJACK,
    };
    const struct blackjack *game = &blackjack.game;
    enum bj_result result = active_hand()->result;
    const char *name = result == BJ_UNDECIDED ? "" : ui_tr(names[result]);
    ui_color color = game->won > 0 ? ui_colors.positive
                   : game->won < 0 ? ui_colors.negative : ui_colors.text;
    char text[48];

    if (card_table_is_moving())
        return;
    ui_say_changes(place.upper);
    if (game->hand_count == 0)
        rb->strlcpy(text, ui_tr(CARDS_PLACE_BET), sizeof(text));
    else if (game->hand_count > 1)
        rb->snprintf(text, sizeof(text), ui_tr(CARDS_IN_ALL), (long)game->won);
    else if (game->won == 0)
        rb->strlcpy(text, name, sizeof(text));
    else
        rb->snprintf(text, sizeof(text), "%s  %+ld", name,
                     (long)game->won);
    ui_text(place.upper, text, color, UI_CENTER);
}

static void draw_betting(void)
{
    struct rect row = place.lower;
    int side = row.h * 5 / 4;
    char label[32], number[12];
    long bet = MIN((long)blackjack.bet, (long)blackjack.game.chips);

    draw_result();
    if (blackjack.game.chips < BET_MIN) {
        ui_button(row, ui_tr(CARDS_NEW_CHIPS), UI_PRIMARY, ID_REFILL);
        return;
    }
    rb->snprintf(label, sizeof(label), ui_tr(CARDS_BET), bet);
    rb->snprintf(number, sizeof(number), "%ld", bet);
    if (ui_is_short_of_room())            /* a large font needs the width */
        side = MIN(side, (row.w - ui_text_width(label)) / 2 -
                         2 * ui_metrics.gap);
    ui_icon_button(rect_cut_left(&row, side), UI_ICON_MINUS, UI_SECONDARY,
                   ID_BET_LESS);
    ui_icon_button(rect_cut_right(&row, side), UI_ICON_PLUS, UI_SECONDARY,
                   ID_BET_MORE);
    row = rect_inset(row, ui_metrics.gap, 0);
    ui_button(row, ui_line_that_fits(rect_inset(row, 4, 0).w, label, number),
              UI_PRIMARY, ID_DEAL);
}

/* ---- the screen ---- */

/* The chips as they were before the round paid, until its last card lies
 * there and says how it went */
static long shown_chips(void)
{
    const struct blackjack *game = &blackjack.game;
    long chips = game->chips;

    if (game->phase != BJ_BETTING || !card_table_is_moving())
        return chips;
    chips -= game->won + game->insurance;
    for (int i = 0; i < game->hand_count; i++)
        chips -= game->hands[i].bet;
    return chips;
}

static void table_draw(void)
{
    static void (*const draw_choices[])(void) = {
        [BJ_BETTING] = draw_betting, [BJ_INSURANCE] = draw_insurance,
        [BJ_PLAYING] = draw_actions,
    };
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    struct rect area = ui_screen_area();
    char chips[32];

    ui_fill(screen, card_table_color());
    rb->snprintf(chips, sizeof(chips), ui_plural(CARDS_CHIPS, shown_chips()),
                 shown_chips());
    ui_header(&area, chips, true);
    card_table_draw();
    if (blackjack.game.hand_count > 0)
        draw_totals();
    draw_choices[blackjack.game.phase]();
    if (card_table_is_moving())
        ui_animate(screen);             /* totals and result follow */
}

static void table_enter(void)
{
    if (blackjack.game.phase == BJ_BETTING)
        take_up_rules();
    fit_table();
    card_table_begin();
    lay_out();
    focus_first_choice();
}

const struct ui_screen blackjack_table_screen = {
    .name = "table", .enter = table_enter, .draw = table_draw,
    .event = table_event, .grid = true,
};
