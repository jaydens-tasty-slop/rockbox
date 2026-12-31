/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "blackjack_rules.h"

#define BLACKJACK 21
#define DEALER_STANDS 17
#define SHOE_PLAYED 75          /* percent of the shoe, then it is shuffled */

/* ---- the shoe ---- */

static void shuffle(struct blackjack *game)
{
    game->shoe_size = game->rules.decks * DECK_SIZE;
    cards_fill(game->shoe, game->rules.decks);
    cards_shuffle(game->shoe, game->shoe_size, &game->random);
    game->dealt = 0;
    game->shuffled = true;
}

/* A round is at most a few dozen cards, but with one deck and many hands the
 * shoe can run out: then the cards on the table stay out of the new one */
static void refill_shoe(struct blackjack *game);

static void deal_card(struct blackjack *game, struct bj_hand *hand)
{
    if (game->dealt == game->shoe_size)
        refill_shoe(game);
    hand->cards[hand->count++] = game->shoe[game->dealt++];
}

/* Move one such card to the used part of the shoe */
static void set_aside(struct blackjack *game, card_t card)
{
    for (int i = game->dealt; i < game->shoe_size; i++)
        if (game->shoe[i] == card) {
            game->shoe[i] = game->shoe[game->dealt];
            game->shoe[game->dealt++] = card;
            return;
        }
}

static void set_hand_aside(struct blackjack *game, const struct bj_hand *hand)
{
    for (int i = 0; i < hand->count; i++)
        set_aside(game, hand->cards[i]);
}

static void refill_shoe(struct blackjack *game)
{
    shuffle(game);
    set_hand_aside(game, &game->dealer);
    for (int i = 0; i < game->hand_count; i++)
        set_hand_aside(game, &game->hands[i]);
}

/* ---- starting ---- */

void bj_set_rules(struct blackjack *game, const struct bj_rules *rules)
{
    game->rules = *rules;
    game->hand_count = 0;
    game->dealer.count = 0;
    game->phase = BJ_BETTING;
    shuffle(game);
}

void bj_refill(struct blackjack *game)
{
    game->chips = CHIPS_AT_START;
}

void bj_start(struct blackjack *game, const struct bj_rules *rules,
              uint32_t seed)
{
    memset(game, 0, sizeof(*game));
    game->random = seed;
    bj_refill(game);
    bj_set_rules(game, rules);
}

/* ---- counting ---- */

int bj_card_value(card_t card)
{
    int rank = card_rank(card);

    return rank >= TEN ? 10 : rank + 1;
}

int bj_total(const struct bj_hand *hand, bool *soft)
{
    int total = 0;
    bool has_ace = false;

    for (int i = 0; i < hand->count; i++) {
        total += bj_card_value(hand->cards[i]);
        has_ace |= card_rank(hand->cards[i]) == ACE;
    }
    *soft = has_ace && total + 10 <= BLACKJACK;
    return *soft ? total + 10 : total;
}

static int total_of(const struct bj_hand *hand)
{
    bool soft;

    return bj_total(hand, &soft);
}

bool bj_is_blackjack(const struct bj_hand *hand)
{
    return hand->count == 2 && !hand->from_split &&
           total_of(hand) == BLACKJACK;
}

static bool is_bust(const struct bj_hand *hand)
{
    return total_of(hand) > BLACKJACK;
}

/* ---- the end of a round ---- */

static enum bj_result compare(const struct bj_hand *hand,
                              const struct bj_hand *dealer)
{
    int total = total_of(hand), against = total_of(dealer);

    if (total > BLACKJACK)
        return BJ_BUST;
    if (bj_is_blackjack(hand) != bj_is_blackjack(dealer))
        return bj_is_blackjack(hand) ? BJ_BLACKJACK : BJ_LOST;
    if (against > BLACKJACK || total > against)
        return BJ_WON;
    return total == against ? BJ_PUSH : BJ_LOST;
}

/* What comes back for a bet, the bet included */
static int payout(int bet, enum bj_result result)
{
    switch (result) {
    case BJ_PUSH:
        return bet;
    case BJ_WON:
        return 2 * bet;
    case BJ_BLACKJACK:
        return bet + bet * 3 / 2;
    default:
        return 0;
    }
}

static void settle(struct blackjack *game)
{
    int staked = game->insurance, returned = 0;

    for (int i = 0; i < game->hand_count; i++) {
        struct bj_hand *hand = &game->hands[i];

        hand->result = compare(hand, &game->dealer);
        staked += hand->bet;
        returned += payout(hand->bet, hand->result);
    }
    if (bj_is_blackjack(&game->dealer))
        returned += 3 * game->insurance;        /* 2 to 1 */
    game->chips += returned;
    game->won = returned - staked;
    game->phase = BJ_BETTING;
}

static bool dealer_draws(const struct blackjack *game)
{
    bool soft;
    int total = bj_total(&game->dealer, &soft);

    return total < DEALER_STANDS ||
           (total == DEALER_STANDS && soft && game->rules.dealer_hits_soft_17);
}

static void dealer_plays(struct blackjack *game)
{
    bool all_bust = true;

    for (int i = 0; i < game->hand_count; i++)
        all_bust &= is_bust(&game->hands[i]);
    while (!all_bust && dealer_draws(game))
        deal_card(game, &game->dealer);
    settle(game);
}

/* ---- playing ---- */

/* Aces that were split get one card each and no more */
static bool is_finished(const struct bj_hand *hand)
{
    return total_of(hand) >= BLACKJACK ||
           (hand->from_split && hand->count == 2 &&
            card_rank(hand->cards[0]) == ACE);
}

/* On to the next hand that still has something to decide; a hand just made
 * by a split gets its second card here */
static void next_hand(struct blackjack *game)
{
    while (++game->active < game->hand_count) {
        struct bj_hand *hand = &game->hands[game->active];

        if (hand->count == 1)
            deal_card(game, hand);
        if (!is_finished(hand))
            return;
    }
    game->active = game->hand_count - 1;
    dealer_plays(game);
}

/* The dealer looks for a blackjack under an ace or a ten first, so that
 * nobody doubles or splits against one */
static void begin_play(struct blackjack *game)
{
    game->phase = BJ_PLAYING;
    if (bj_is_blackjack(&game->dealer) || bj_is_blackjack(&game->hands[0]))
        settle(game);
}

bool bj_deal(struct blackjack *game, int bet)
{
    if (game->phase != BJ_BETTING || bet < BET_MIN || bet % BET_MIN ||
        bet > game->chips)
        return false;

    game->shuffled = false;
    if (game->dealt * 100 >= game->shoe_size * SHOE_PLAYED)
        shuffle(game);
    memset(game->hands, 0, sizeof(game->hands));
    memset(&game->dealer, 0, sizeof(game->dealer));
    game->hand_count = 1;
    game->active = 0;
    game->insurance = 0;
    game->won = 0;
    game->hands[0].bet = bet;
    game->chips -= bet;
    for (int i = 0; i < 2; i++) {
        deal_card(game, &game->hands[0]);
        deal_card(game, &game->dealer);
    }
    /* the dealer's first card is the one that shows */
    if (card_rank(game->dealer.cards[0]) == ACE && game->chips >= bet / 2)
        game->phase = BJ_INSURANCE;
    else
        begin_play(game);
    return true;
}

bool bj_insure(struct blackjack *game, bool yes)
{
    if (game->phase != BJ_INSURANCE)
        return false;
    if (yes) {
        game->insurance = game->hands[0].bet / 2;
        game->chips -= game->insurance;
    }
    begin_play(game);
    return true;
}

static bool can_split(const struct blackjack *game, const struct bj_hand *hand)
{
    return hand->count == 2 && game->hand_count < HANDS_MAX &&
           bj_card_value(hand->cards[0]) == bj_card_value(hand->cards[1]) &&
           game->chips >= hand->bet;
}

bool bj_can(const struct blackjack *game, enum bj_action action)
{
    const struct bj_hand *hand = &game->hands[game->active];

    if (game->phase != BJ_PLAYING)
        return false;
    switch (action) {
    case BJ_DOUBLE:
        return hand->count == 2 && game->chips >= hand->bet &&
               (!hand->from_split || game->rules.double_after_split);
    case BJ_SPLIT:
        return can_split(game, hand);
    default:
        return true;
    }
}

/* The second card starts a hand of its own, played after this one */
static void split(struct blackjack *game)
{
    struct bj_hand *hand = &game->hands[game->active];
    struct bj_hand *other = hand + 1;

    memmove(other + 1, other,
            (game->hand_count - game->active - 1) * sizeof(*other));
    memset(other, 0, sizeof(*other));
    game->hand_count++;
    game->chips -= hand->bet;
    other->bet = hand->bet;
    other->cards[other->count++] = hand->cards[--hand->count];
    hand->from_split = other->from_split = true;
    deal_card(game, hand);
}

bool bj_act(struct blackjack *game, enum bj_action action)
{
    struct bj_hand *hand = &game->hands[game->active];
    bool over = action == BJ_STAND || action == BJ_DOUBLE;

    if (!bj_can(game, action))
        return false;
    switch (action) {
    case BJ_DOUBLE:
        game->chips -= hand->bet;
        hand->bet *= 2;
        deal_card(game, hand);
        break;
    case BJ_HIT:
        deal_card(game, hand);
        break;
    case BJ_SPLIT:
        split(game);
        break;
    default:
        break;
    }
    if (over || is_finished(hand))
        next_hand(game);
    return true;
}

/* ---- checking ---- */

static bool hand_is_valid(const struct bj_hand *hand)
{
    if (hand->count > HAND_CARDS_MAX || hand->bet < 0)
        return false;
    for (int i = 0; i < hand->count; i++)
        if (hand->cards[i] >= DECK_SIZE)
            return false;
    return true;
}

static bool shoe_is_valid(const struct blackjack *game)
{
    uint8_t seen[DECK_SIZE] = { 0 };

    if (game->rules.decks < 1 || game->rules.decks > DECKS_MAX ||
        game->shoe_size != game->rules.decks * DECK_SIZE ||
        game->dealt > game->shoe_size)
        return false;
    for (int i = 0; i < game->shoe_size; i++)
        if (game->shoe[i] >= DECK_SIZE ||
            ++seen[game->shoe[i]] > game->rules.decks)
            return false;
    return true;
}

bool bj_is_valid(const struct blackjack *game)
{
    if (!shoe_is_valid(game) || !hand_is_valid(&game->dealer) ||
        game->chips < 0 || game->phase > BJ_PLAYING ||
        game->hand_count > HANDS_MAX)
        return false;
    if (game->phase != BJ_BETTING &&
        (game->active >= game->hand_count || game->dealer.count < 2))
        return false;
    for (int i = 0; i < game->hand_count; i++)
        if (!hand_is_valid(&game->hands[i]))
            return false;
    return true;
}
