/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The table of solitaire.
 *
 * A press or a tap picks cards up and shows where they would go; the second
 * one puts them there. A finger can also drag them. */
#include "solitaire.h"
#include "solitaire_advice.h"
#include "solitaire_board.h"

enum {
    ID_PILES = 1,                       /* one for each pile */
    ID_UNDO = ID_PILES + PILES,
    ID_HINT,
};

#define AUTOMATIC_TICKS (HZ / 14)       /* from one card going up to the next */
#define PICKED_LIFT     (UI_SMALL ? -2 : -4)
#define CARD_CORNER     3               /* the radius of a card's corners */
#define IDLE_SECONDS    60              /* then the clock waits */

static struct rect status_area;
static long last_input;
static bool clock_runs;

/* ---- what is picked up ---- */

static struct {
    bool active;
    int from;
    struct move options[OPTIONS_MAX];
    int count, current;
} pick;

/* "7 H on 8 S", "A H on top" */
static void say_option(struct move move)
{
    const struct pile *from = &solitaire.game.piles[move.from];
    const struct pile *to = &solitaire.game.piles[move.to];
    char text[32] = "";

    if (!ui_speaks())
        return;
    card_add_words(text, sizeof(text), from->cards[from->count - move.count]);
    rb->strlcat(text, " on ", sizeof(text));
    if (is_foundation(move.to))
        rb->strlcat(text, "top", sizeof(text));
    else if (to->count)
        card_add_words(text, sizeof(text), pile_top(to));
    else
        rb->snprintf(text + rb->strlen(text), 4, "%d", move.to - COLUMN + 1);
    ui_say(text);
}

static void lift_run(int from, int run)
{
    const struct pile *pile = &solitaire.game.piles[from];

    card_table_unpick_all();
    for (int i = pile->count - run; i < pile->count; i++)
        card_table_pick(pile->cards[i]);
}

static void lift_picked(void)
{
    say_option(pick.options[pick.current]);
    lift_run(pick.from, pick.options[pick.current].count);
    card_table_lift(0, PICKED_LIFT);
    ui_redraw();
}

static void put_back(void)
{
    if (!pick.active)
        return;
    pick.active = false;
    board_lay_out(&solitaire.game, NULL);
}

/* `run` cards of a pile, or 0 for those that have the best move. false: they
 * can't go anywhere. */
static bool pick_up(int from, int run)
{
    put_back();
    pick.count = solitaire_options(&solitaire.game, from, run, pick.options);
    if (pick.count == 0)
        return false;
    pick.active = true;
    pick.from = from;
    pick.current = 0;
    lift_picked();
    return true;
}

static void show_other_option(int step)
{
    pick.current = (pick.current + step + pick.count) % pick.count;
    lift_picked();
}

/* ---- moves ---- */

/* Cards nothing needs go up after the player's move, one by one */
static void move_automatically(uint8_t delays[DECK_SIZE])
{
    struct solitaire *game = &solitaire.game;
    int waits = 0;

    while (solitaire_auto_move(game)) {
        struct past_move last = game->log[game->log_count - 1];
        if (is_foundation(last.to))
            delays[pile_top(&game->piles[last.to])] =
                MIN(++waits * AUTOMATIC_TICKS, 255);
    }
}

static void after_move(struct move move)
{
    static uint8_t delays[DECK_SIZE];

    memset(delays, 0, sizeof(delays));
    pick.active = false;
    solitaire_count_first_move();
    /* a card taken down on purpose stays there */
    if (solitaire.settings.automatic && !is_foundation(move.from))
        move_automatically(delays);
    board_lay_out(&solitaire.game, delays);
    if (solitaire_is_won(&solitaire.game)) {
        solitaire_count_win();
        solitaire_show_win();
    }
}

static bool make_move(struct move move)
{
    if (!solitaire_move(&solitaire.game, move))
        return false;
    ui_log("move %d>%d x%d", move.from, move.to, move.count);
    after_move(move);
    return true;
}

static void undo(void)
{
    pick.active = false;
    if (solitaire_undo(&solitaire.game))
        board_lay_out(&solitaire.game, NULL);
    else {
        ui_toast(ui_tr(CARDS_NOTHING_TO_UNDO));
        return;
    }
    ui_say("OK");
}

/* Pick up the best move, so that one more press makes it */
static void show_hint(void)
{
    struct move move;

    switch (solitaire_hint(&solitaire.game, &move)) {
    case HINT_MOVE:
        pick_up(move.from, move.count);
        while (pick.options[pick.current].to != move.to)
            pick.current++;
        ui_set_focus(ID_PILES + move.from);
        break;
    case HINT_DRAW:
        put_back();
        ui_set_focus(ID_PILES + STOCK);
        ui_toast(ui_tr(CARDS_HINT_DRAW));
        break;
    default:
        put_back();
        ui_toast(ui_tr(CARDS_HINT_NONE));
        break;
    }
}

/* ---- a press or a tap ---- */

static void cannot_move(int pile)
{
    int top = pile_top(&solitaire.game.piles[pile]);

    if (top >= 0)
        card_table_shake(top);
    ui_say("No");
}

/* Put what is picked on another pile, if it may go there */
static bool put_on(int pile)
{
    struct move move = pick.options[pick.current];

    if (!pick.active || pile == pick.from)
        return false;
    /* any foundation will do for a card that goes to one */
    if (is_foundation(pile))
        move.to = FOUNDATION +
            card_suit(pile_top(&solitaire.game.piles[pick.from]));
    else
        move.to = pile;
    return make_move(move);
}

/* `run`: the cards from the one tapped on, 0 with keys */
static void activate_pile(int pile, int run)
{
    if (pile == STOCK) {
        put_back();
        make_move(solitaire_draw_move(&solitaire.game));
    } else if (pick.active && pile == pick.from &&
               (run == 0 || run == pick.options[pick.current].count))
        make_move(pick.options[pick.current]);
    else if (!put_on(pile) && !pick_up(pile, run))
        cannot_move(pile);
}

static void activate(const struct ui_event *event)
{
    int pile = event->target - ID_PILES;
    int run = 0;

    if (event->target == ID_UNDO)
        undo();
    else if (event->target == ID_HINT)
        show_hint();
    else {
        if (!ui_is_focused(event->target))      /* a finger */
            run = board_run_at(&solitaire.game, pile, event->y);
        activate_pile(pile, run);
    }
}

static bool go_back(void)
{
    if (!pick.active)
        return false;
    put_back();
    ui_say("Cancelled");
    return true;
}

/* ---- keys ---- */

static int last_column = COLUMN;

/* Up and Down go between the columns, the top row and the two buttons. From
 * the columns the way up is to what is used most, the waste. */
static void move_focus(bool up)
{
    int focus = ui_focus(), pile = focus - ID_PILES;
    int column = ID_PILES + last_column;
    int top_row = ID_PILES + (last_column == COLUMN ? STOCK : WASTE);

    if (pile >= COLUMN && pile < PILES) {
        last_column = pile;
        top_row = ID_PILES + (pile == COLUMN ? STOCK : WASTE);
        ui_set_focus_only(up ? top_row : ID_UNDO);
    } else if (pile >= 0 && pile < COLUMN)
        ui_set_focus_only(up ? ID_UNDO : column);
    else
        ui_set_focus_only(up == !UI_TOUCH ? column : top_row);
}

static bool direction_key(const struct ui_event *event)
{
    bool vertical = event->type == UI_KEY_UP || event->type == UI_KEY_DOWN;

    if (!pick.active) {
        if (!vertical)
            return false;               /* the library moves along the row */
        if (event->repeat == 0)
            move_focus(event->type == UI_KEY_UP);
        return true;
    }
    if (event->repeat > 0)
        return true;
    if (vertical)
        go_back();
    else
        show_other_option(event->type == UI_KEY_RIGHT ? 1 : -1);
    return true;
}

/* ---- a finger ---- */

static struct {
    bool ready;                         /* the finger has just landed */
    bool active;
    int from, run;
} drag;

static bool start_drag(int x, int y)
{
    int pile = board_pile_at(x, y);

    drag.ready = false;
    if (pile <= STOCK)
        return false;
    drag.run = board_run_at(&solitaire.game, pile, y);
    if (drag.run == 0)
        return false;
    put_back();
    drag.from = pile;
    drag.active = true;
    lift_run(pile, drag.run);
    ui_redraw();
    return true;
}

static bool drag_to(const struct ui_event *event)
{
    if (drag.ready && !start_drag(event->start_x, event->start_y))
        return false;
    if (!drag.active)
        return false;
    card_table_lift(event->x - event->start_x, event->y - event->start_y);
    return true;
}

static int overlap(struct rect a, struct rect b)
{
    struct rect both = rect_intersection(a, b);

    return rect_is_empty(both) ? 0 : both.w * both.h;
}

/* The pile that the dragged cards may go to and lie over the most, or -1 */
static int pile_under_drag(void)
{
    const struct solitaire *game = &solitaire.game;
    const struct pile *from = &game->piles[drag.from];
    struct rect card = card_table_seen(from->cards[from->count - drag.run]);
    int best = -1, most = 0;

    for (int pile = FOUNDATION; pile < PILES; pile++) {
        struct move move = { drag.from, pile, drag.run };
        int covered = overlap(card, board_pile_area(pile));

        if (is_foundation(pile))
            move.to = FOUNDATION + card_suit(pile_top(from));
        if (covered > most && solitaire_can_move(game, move)) {
            most = covered;
            best = move.to;
        }
    }
    return best;
}

static bool drop(void)
{
    int to;

    if (!drag.active)
        return false;
    drag.active = false;
    to = pile_under_drag();
    if (to < 0 || !make_move((struct move){ drag.from, to, drag.run }))
        board_lay_out(&solitaire.game, NULL);           /* they slide back */
    return true;
}

/* A card of the first column lies where a swipe back begins */
static bool owns_drag(int x, int y)
{
    int pile = board_pile_at(x, y);

    return pile > STOCK && board_run_at(&solitaire.game, pile, y) > 0;
}

/* ---- events ---- */

static bool handle_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event);
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        return direction_key(event);
    case UI_KEY_BACK:
        return go_back();
    case UI_KEY_MENU:
        put_back();
        solitaire_open_menu();
        return true;
    case UI_TOUCH_DOWN:
        drag.ready = true;
        return false;
    case UI_TOUCH_DRAG:
        return drag_to(event);
    case UI_TOUCH_UP:
        return drop();
    case UI_TOUCH_TAP:
        put_back();
        return true;
    default:
        return false;
    }
}

/* ---- the time ---- */

/* It runs from the first move, while the player is there */
static void set_clock(bool runs)
{
    /* setting the rate begins a new second */
    if (runs != clock_runs)
        ui_set_tick_rate(runs ? 1 : 0);
    clock_runs = runs;
}

static void run_clock(void)
{
    last_input = *rb->current_tick;
    set_clock(solitaire.in_play);
}

static void table_tick(void)
{
    if (TIME_AFTER(*rb->current_tick, last_input + IDLE_SECONDS * HZ)) {
        set_clock(false);
        return;
    }
    solitaire.seconds++;
    if (solitaire.settings.show_status)
        ui_redraw_rect(status_area);
}

static bool table_event(const struct ui_event *event)
{
    bool used = handle_event(event);

    if (ui_current() == &solitaire_table_screen)
        run_clock();
    return used;
}

/* ---- drawing ---- */

static void format_status(char *text, size_t size)
{
    char time[16], moves[12];

    if (!solitaire.settings.show_status) {
        rb->strlcpy(text, ui_tr(CARDS_SOLITAIRE), size);
        return;
    }
    ui_format_seconds(time, sizeof(time), solitaire.seconds);
    if (ui_has_few_lines()) {
        rb->strlcpy(text, time, size);
        return;
    }
    rb->snprintf(moves, sizeof(moves), "%d", solitaire.game.moves);
    ui_format(text, size, UI_SMALL ? "{1}  {2}"
              : ui_plural(CARDS_STATUS, solitaire.game.moves), time, moves);
}

#if !UI_TOUCH
static int button_width(int height)
{
    return height * 5 / 4;
}

/* The title bar, or between rounded corners at the bottom: at the top those
 * leave no room beside the title */
static struct rect buttons_bar(void)
{
    struct rect area = ui_screen_area(), bar;

    if (!ui_corner_rows())
        return status_area;
    bar = rect_inset(ui_cut_footer(&area, ui_metrics.text), 0, 1);
    return rect_centered(bar, 2 * button_width(bar.h) + 1, bar.h);
}
#endif

/* Undo and Hint: a bar for the thumb below the board, or small ones where the
 * board needs the height */
static void draw_buttons(struct rect bar)
{
#if UI_TOUCH
    int width = rect_column(bar, 0, 3, ui_metrics.gap).w;
    struct rect undo = rect_cut_right(&bar, width);
    rect_cut_right(&bar, ui_metrics.gap);
    struct rect hint = rect_cut_right(&bar, width);

    ui_button(hint, ui_tr(CARDS_HINT), UI_SECONDARY, ID_HINT);
    ui_button(undo, ui_tr(CARDS_UNDO), UI_SECONDARY, ID_UNDO);
#else
    int width = button_width(bar.h);
    struct rect undo = rect_inset(rect_cut_right(&bar, width), 0, 1);
    struct rect hint = rect_inset(rect_cut_right(&bar, width + 1), 0, 1);

    ui_button(hint, "?", UI_SECONDARY, ID_HINT);
    ui_name(ID_HINT, "Hint");
    ui_icon_button(undo, UI_ICON_UNDO, UI_SECONDARY, ID_UNDO);
#endif
}

static struct rect draw_bars(void)
{
    struct rect area = ui_screen_area();
    char status[48];

    format_status(status, sizeof(status));
    status_area = area;
    status_area.h = ui_metrics.header;
#if !UI_TOUCH
    if (ui_has_large_font() && !ui_corner_rows()) {
        /* its title would go on below the buttons */
        struct rect title = area;
        rect_cut_right(&title, 2 * button_width(status_area.h));
        ui_header(&title, status, true);
        rect_cut_top(&area, title.y - area.y);
    } else
#endif
    ui_header(&area, status, true);
#if UI_TOUCH
    draw_buttons(rect_cut_bottom(&area, ui_metrics.target));
#else
    draw_buttons(buttons_bar());
#endif
    return area;
}

/* The open cards of a column from the front one back, and "+2" for those face
 * down */
static void add_column_words(char *text, size_t size, const struct pile *pile)
{
    for (int i = pile->count - 1; i >= pile->hidden; i--) {
        card_add_words(text, size, pile->cards[i]);
        rb->strlcat(text, ". ", size);
    }
    if (pile->hidden) {
        size_t length = rb->strlen(text);
        rb->snprintf(text + length, size - length, "+%d", pile->hidden);
    }
}

/* What a pile is called for who doesn't see it: "3: 7 H. 8 S. +2" */
static const char *pile_words(int number)
{
    static const char suits[] = "SHCD";
    static char text[128];
    const struct pile *pile = &solitaire.game.piles[number];

    text[0] = '\0';
    if (is_column(number)) {
        rb->snprintf(text, sizeof(text), "%d: ", number - COLUMN + 1);
        add_column_words(text, sizeof(text), pile);
    } else if (number == STOCK)
        rb->snprintf(text, sizeof(text), "Queue %d", pile->count);
    else {
        rb->strlcpy(text, number == WASTE ? "Open " : "Top ", sizeof(text));
        if (pile->count)
            card_add_words(text, sizeof(text), pile_top(pile));
        else if (is_foundation(number))
            rb->snprintf(text, sizeof(text), "Top %c",
                         suits[number - FOUNDATION]);
    }
    return text;
}

/* What a press would pick up */
static void draw_focus(int pile)
{
    struct move options[OPTIONS_MAX];
    int run = 1;

    if (!ui_is_focused(ID_PILES + pile))
        return;
    if (solitaire_options(&solitaire.game, pile, 0, options) > 0)
        run = options[0].count;
    card_draw_frame(board_run_area(&solitaire.game, pile, run),
                    ui_colors.accent);
}

static void draw_pick(void)
{
    struct move move = pick.options[pick.current];
    struct rect run = board_run_area(&solitaire.game, move.from, move.count);

    card_draw_frame(board_run_area(&solitaire.game, move.to, 1),
                    ui_colors.positive);
    card_draw_frame(rect_offset(run, 0, PICKED_LIFT), ui_colors.accent);
}

static void table_draw(void)
{
    ui_fill((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT }, card_table_color());
    /* the first target has the focus at first: the stock */
    for (int pile = 0; pile < PILES; pile++) {
        ui_target(board_pile_area(pile), ID_PILES + pile);
        ui_name(ID_PILES + pile, pile_words(pile));
    }
    draw_bars();

    board_draw_places(&solitaire.game);
    card_table_draw();
    if (pick.active)
        draw_pick();
    else
        for (int pile = 0; pile < PILES; pile++)
            draw_focus(pile);
}

/* ---- */

/* The board has the width of the screen and what the bars leave of its
 * height */
static void fit_board(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

    rect_cut_top(&screen, ui_metrics.header + 1);
#if UI_TOUCH
    rect_cut_bottom(&screen, ui_metrics.target + ui_metrics.margin +
                             ui_metrics.gap / 2);
#else
    rect_cut_bottom(&screen, MAX(ui_corner_rows(), 1));
#endif
    screen = rect_inset(screen, UI_SMALL ? 0 : 1, 0);
    board_init(ui_inside_corners(screen, CARD_CORNER));
}

static void table_enter(void)
{
    static bool dealt_out;              /* once, when the game opens */

    pick.active = drag.active = false;
    fit_board();
    card_art_set_four_colors(solitaire.settings.four_colors);
    if (!dealt_out && solitaire.game.moves == 0)
        board_deal_out(&solitaire.game);
    else
        board_lay_out(&solitaire.game, NULL);
    dealt_out = true;
    clock_runs = false;
    run_clock();
}

void solitaire_table_deal(void)
{
    pick.active = drag.active = false;
    board_deal_out(&solitaire.game);
}

const struct ui_screen solitaire_table_screen = {
    .name = "table", .enter = table_enter, .draw = table_draw,
    .event = table_event, .owns_drag = owns_drag, .tick = table_tick,
    .grid = true, UI_PAUSES_LOCKED(ui_always, NULL)
};
