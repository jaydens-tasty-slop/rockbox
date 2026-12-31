/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "solitaire_board.h"

#define WASTE_SHOWN     3           /* cards of the waste, side by side */
#define DEAL_TICKS      2           /* from one card dealt to the next */

#if UI_SMALL
#define GAP             1
#define ROW_GAP         3
#define HIDDEN_STEP     3           /* what shows of a covered card */
#define HIDDEN_STEP_MIN 2
#define OPEN_STEP_MIN   5
#else
#define GAP             3
#define ROW_GAP         7
#define HIDDEN_STEP     6
#define HIDDEN_STEP_MIN 3
#define OPEN_STEP_MIN   8
#endif

CARD_ART_ROOM(LCD_WIDTH / COLUMNS);

static struct rect board;
static int card_width, card_height;

void board_init(struct rect area)
{
    card_width = (area.w - (COLUMNS + 1) * GAP) / COLUMNS;
    card_height = card_width * 7 / 5;
    board = rect_centered(area, COLUMNS * card_width + (COLUMNS - 1) * GAP,
                          area.h);
    card_table_init(card_width, card_height);
}

/* ---- the piles ---- */

/* The top row is in the columns' places: the stock, the waste over two of
 * them, the foundations over the last four */
static struct rect first_card(int pile)
{
    int place = pile == STOCK ? 0
              : pile == WASTE ? 1
              : is_foundation(pile) ? pile - FOUNDATION + COLUMNS - SUITS
              : pile - COLUMN;
    int y = is_column(pile) ? board.y + card_height + ROW_GAP : board.y;

    return (struct rect){ board.x + place * (card_width + GAP), y,
                          card_width, card_height };
}

static int waste_step(void)
{
    return (card_width + GAP) / 2;
}

struct rect board_pile_area(int pile)
{
    struct rect r = first_card(pile);

    if (is_column(pile))
        r.h = rect_bottom(board) - r.y;
    else if (pile == WASTE)
        r.w += (WASTE_SHOWN - 1) * waste_step();
    return r;
}

int board_pile_at(int x, int y)
{
    for (int pile = 0; pile < PILES; pile++)
        if (rect_contains(rect_inset(board_pile_area(pile), -GAP / 2 - 1,
                                     -ROW_GAP / 2), x, y))
            return pile;
    return -1;
}

/* ---- the cards of a column ---- */

struct steps { int hidden, open; };

/* A long column is pushed together until it fits */
static struct steps column_steps(const struct pile *pile)
{
    struct steps steps = { HIDDEN_STEP, card_index_height() };
    int room = board_pile_area(COLUMN).h - card_height;
    int open = pile->count - pile->hidden - 1;

    if (pile->hidden * steps.hidden + open * steps.open <= room || open <= 0)
        return steps;
    steps.open = (room - pile->hidden * steps.hidden) / open;
    if (steps.open < card_index_height() * 3 / 4) {
        steps.hidden = HIDDEN_STEP_MIN;
        steps.open = MIN((room - pile->hidden * steps.hidden) / open,
                         card_index_height());
    }
    steps.open = MAX(steps.open, OPEN_STEP_MIN);
    return steps;
}

static int column_card_y(const struct pile *pile, int index)
{
    struct steps steps = column_steps(pile);

    return MIN(index, pile->hidden) * steps.hidden +
           MAX(index - pile->hidden, 0) * steps.open;
}

/* The last cards of the waste lie side by side */
static int waste_card_x(const struct pile *pile, int index)
{
    int first_shown = MAX(pile->count - WASTE_SHOWN, 0);

    return MAX(index - first_shown, 0) * waste_step();
}

static struct rect card_area(const struct solitaire *game, int id, int index)
{
    const struct pile *pile = &game->piles[id];
    struct rect r = first_card(id);

    if (is_column(id))
        r.y += column_card_y(pile, index);
    else if (id == WASTE)
        r.x += waste_card_x(pile, index);
    return r;
}

struct rect board_run_area(const struct solitaire *game, int id, int run)
{
    int count = game->piles[id].count;

    if (run == 0 || count == 0)
        return first_card(id);
    return rect_union(card_area(game, id, count - run),
                      card_area(game, id, count - 1));
}

int board_run_at(const struct solitaire *game, int id, int y)
{
    const struct pile *pile = &game->piles[id];

    if (!is_column(id))
        return MIN(pile->count, 1);
    for (int index = pile->count - 1; index >= pile->hidden; index--) {
        struct rect r = card_area(game, id, index);
        /* below the last card is close enough to it */
        if (y >= r.y)
            return y < rect_bottom(r) + card_height ? pile->count - index : 0;
    }
    return 0;
}

/* ---- drawing ---- */

void board_draw_places(const struct solitaire *game)
{
    for (int id = 0; id < PILES; id++) {
        struct rect r = first_card(id);

        if (id == WASTE)
            continue;
        card_draw_slot(r.x, r.y, is_foundation(id) ? id - FOUNDATION : -1);
    }
    /* the waste can be turned over there */
    if (game->piles[STOCK].count == 0 && game->piles[WASTE].count > 0) {
        struct rect r = first_card(STOCK);
        int size = card_width * 2 / 3;
        ui_icon(rect_centered(r, size, size), UI_ICON_UNDO,
                ui_colors.text_dim);
    }
}

static void put_pile(const struct solitaire *game, int id)
{
    const struct pile *pile = &game->piles[id];

    for (int i = 0; i < pile->count; i++) {
        struct rect r = card_area(game, id, i);
        card_table_put(pile->cards[i], pile->cards[i], r.x, r.y,
                       id != STOCK && i >= pile->hidden);
    }
}

static void put_all(const struct solitaire *game)
{
    for (int id = 0; id < PILES; id++)
        put_pile(game, id);
    card_table_end();
}

void board_lay_out(const struct solitaire *game, const uint8_t *delays)
{
    card_table_begin();
    for (int card = 0; delays && card < DECK_SIZE; card++)
        card_table_delay(card, delays[card]);
    put_all(game);
}

void board_deal_out(const struct solitaire *game)
{
    struct rect stock = first_card(STOCK);
    int dealt = 0;

    card_table_begin();
    for (int card = 0; card < DECK_SIZE; card++)
        card_table_enter_from(card, stock.x, stock.y);
    for (int row = 0; row < COLUMNS; row++)
        for (int column = row; column < COLUMNS; column++)
            card_table_delay(game->piles[COLUMN + column].cards[row],
                             dealt++ * DEAL_TICKS);
    put_all(game);
}
