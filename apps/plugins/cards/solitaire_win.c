/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game is won: the cards fly from where they are into a fan for each suit,
 * and a wave runs along the fans once. The result and the next deal are there
 * from the start. */
#include "solitaire.h"
#include "card_table.h"
#include "solitaire_board.h"

enum { ID_NEW_DEAL = 1, ID_RECORDS };

#define FLIGHT_TICKS    (HZ / 2)
#define NEXT_RANK_TICKS (HZ / 40)       /* the aces fly first */
#define WAVE_START      (HZ * 9 / 10)
#define WAVE_TICKS      (HZ / 3)        /* a card's hop */
#define WAVE_HEIGHT     (UI_SMALL ? 5 : 12)
#define SHOW_TICKS      (WAVE_START + WAVE_TICKS + \
                         (RANKS + SUITS) * NEXT_RANK_TICKS)

static struct { short x, y; } start[DECK_SIZE];
static long won_at;
static struct rect card_size;

/* ---- where a card is ---- */

/* The fans in an area: rows of 13 cards that overlap both ways */
static struct rect fan_place(struct rect area, card_t card)
{
    int across = area.w - card_size.w, down = area.h - card_size.h;
    struct rect r = card_size;

    r.x = area.x + across * card_rank(card) / (RANKS - 1);
    r.y = area.y + down * card_suit(card) / (SUITS - 1);
    return r;
}

static int flight_progress(card_t card, enum ui_easing easing)
{
    struct ui_anim flight;

    ui_anim_start(&flight, 0, 1000, FLIGHT_TICKS, easing);
    flight.start_tick = won_at +
        (card_rank(card) + card_suit(card)) * NEXT_RANK_TICKS;
    return ui_anim_value(&flight);
}

/* How far the wave lifts a card: a hop when it comes by */
static int wave_height(card_t card)
{
    int since = ui_now() - won_at - WAVE_START -
                (card_rank(card) + card_suit(card)) * NEXT_RANK_TICKS;

    if (since <= 0 || since >= WAVE_TICKS)
        return 0;
    return 4 * WAVE_HEIGHT * since * (WAVE_TICKS - since) /
           (WAVE_TICKS * WAVE_TICKS);
}

/* Across and down don't keep the same pace, which bends the path */
static struct rect card_place(struct rect area, card_t card)
{
    struct rect r = fan_place(area, card);
    int across = flight_progress(card, UI_EASE_OUT);
    int down = flight_progress(card, UI_EASE_IN_OUT);

    r.x = start[card].x + (r.x - start[card].x) * across / 1000;
    r.y = start[card].y + (r.y - start[card].y) * down / 1000 -
          wave_height(card);
    return r;
}

static void draw_fans(struct rect area)
{
    for (int card = 0; card < DECK_SIZE; card++) {
        struct rect r = card_place(area, card);
        card_draw(r.x, r.y, card, true, 100);
    }
}

/* ---- the screen ---- */

static void win_draw(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    const struct solitaire_record *record =
        &solitaire.records[solitaire.game.draw_count == 3];
    struct rect area = ui_screen_area();
    char time[16], best[16], text[64], moves[32];

    ui_fill(screen, card_table_color());
    ui_header(&area, ui_tr(CARDS_YOU_WON), false);
    rect_cut_bottom(&area, ui_metrics.gap);
    ui_button_pair(&area,
                   (struct ui_choice){ ui_tr(CARDS_RECORDS), UI_SECONDARY,
                                       ID_RECORDS },
                   (struct ui_choice){
                       ui_line_that_fits(area.w / 2 - 3 * ui_metrics.gap,
                                         ui_tr(CARDS_NEW_DEAL),
                                         ui_tr(CARDS_NEW_DEAL_SHORT)),
                       UI_PRIMARY, ID_NEW_DEAL });
    rect_cut_bottom(&area, ui_metrics.gap);

    ui_format_seconds(best, sizeof(best), record->best_seconds);
    rb->snprintf(moves, sizeof(moves), "%d", solitaire.game.moves);
    ui_format(text, sizeof(text), ui_tr(CARDS_MOVES_BEST), moves, best);
    rb->snprintf(moves, sizeof(moves),
                 ui_plural(CARDS_MOVES, solitaire.game.moves),
                 solitaire.game.moves);
    ui_text(rect_cut_bottom(&area, ui_metrics.text),
            ui_line_that_fits(area.w, text, moves),
            ui_colors.text_dim, UI_CENTER);
    rect_cut_bottom(&area, ui_metrics.gap);
    ui_format_seconds(time, sizeof(time), solitaire.seconds);
    ui_digits(rect_cut_bottom(&area, area.h / 5), time, ui_colors.text,
              UI_CENTER);
    rect_cut_bottom(&area, 2 * ui_metrics.gap);
    rect_cut_top(&area, ui_metrics.gap);

    draw_fans(area);
    if (TIME_BEFORE(ui_now(), won_at + SHOW_TICKS))
        ui_animate(screen);
}

static bool win_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_RECORDS) {
        solitaire_open_records();
        return true;
    }
    solitaire_start_new_deal();
    ui_replace(&solitaire_table_screen);
    solitaire_table_deal();
    return true;
}

static void win_enter(void)
{
    ui_set_focus(ID_NEW_DEAL);
}

static const struct ui_screen win_screen = {
    .name = "won", .enter = win_enter, .draw = win_draw, .event = win_event,
};

void solitaire_show_win(void)
{
    for (int card = 0; card < DECK_SIZE; card++) {
        struct rect seen = card_table_seen(card);
        start[card].x = seen.x;
        start[card].y = seen.y;
        card_size = seen;
    }
    won_at = *rb->current_tick;
    ui_replace(&win_screen);
}
