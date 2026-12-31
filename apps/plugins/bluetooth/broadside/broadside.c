/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Broadside: two fleets that can't see each other. The screen shows one sea at
 * a time: theirs while I aim, mine while they do. */
#define TEXTS_FOR_broadside
#include "plugin.h"
#include "../multiplayer/mp_board.h"
#include "../multiplayer/mp_lobby.h"
#include "sea.h"
#include "sea_draw.h"
#include "plugintexts/bluetooth_english.h"

#define TICK_HZ         20
#define SHOW_TICKS      (HZ * 3 / 2)    /* a shot's outcome, before the next */
#define THINK_TICKS     (HZ * 4 / 5)    /* the computer */

enum { ID_BOARD = 1, ID_SHUFFLE, ID_READY };

/* The first byte of a message */
enum
{
    MESSAGE_READY,
    MESSAGE_SHOT,               /* place */
    MESSAGE_RESULT,             /* place, hit, sunk + 1, ship's place, upright,
                                 * lost */
};
#define RESULT_SIZE 7

static enum
{
    PLACING,
    WAITING,                    /* for the other one's fleet */
    AIMING,
    FIRED,                      /* the answer is on its way */
    THEY_AIM,
    SHOWING,                    /* what the last shot did, until `next_at` */
} phase;

static struct fleet mine, computers;
static struct chart theirs, computers_chart;     /* what each knows */
static bool they_are_ready, my_turn, game_over, i_won;
static int waiting_shot;                /* came while I still look; or -1 */
static int aim;                         /* by touch; or -1 */
static int picked;                      /* the ship being placed; or -1 */
static int last_place;                  /* of the last shot; or -1 */
static long next_at;
static int news;                        /* what the shot did, a text; or 0 */
static int news_ship;                   /* the length of the ship in it */

static void draw_place(struct rect r, int place);
static int place_marks(int place);
static struct mp_board board = {
    .style = MP_BOARD_PLAIN, .columns = SEA_SIZE, .rows = SEA_SIZE,
    .id = ID_BOARD, .draw_piece = draw_place, .marks = place_marks,
};

/* My own sea shows: while I place, and while they fire */
static bool shows_mine(void)
{
    return phase <= WAITING || phase == THEY_AIM
        || (phase == SHOWING && !my_turn);
}

/* ---- The course of the game ---- */

static void next_turn(void)
{
    phase = my_turn ? AIMING : THEY_AIM;
    next_at = *rb->current_tick + THINK_TICKS;
    aim = last_place = -1;
    news = 0;
    if (my_turn)
        ui_set_focus(ID_BOARD);
    ui_redraw();
}

static void begin_if_ready(void)
{
    if (phase != WAITING || !they_are_ready)
        return;
    my_turn = mp_moves_first();
    next_turn();
}

static void tell_news(const struct shot_result *result)
{
    if (result->sunk >= 0)
    {
        news = my_turn ? BT_SEA_YOU_SANK : BT_SEA_THEY_SANK;
        news_ship = ship_lengths[result->sunk];
    }
    else
        news = result->hit ? BT_SEA_HIT : BT_SEA_MISS;
}

static const char *news_text(void)
{
    static char text[96];

    if (news != BT_SEA_YOU_SANK && news != BT_SEA_THEY_SANK)
        return ui_tr(news);
    rb->snprintf(text, sizeof(text), ui_tr(news), news_ship);
    return text;
}

/* For speech: "B7, Hit!" */
static const char *shot_text(int place)
{
    static char text[112];
    char name[8];

    mp_board_place_name(&board, place, name);
    rb->snprintf(text, sizeof(text), "%s, %s", name, news_text());
    return text;
}

static void show_outcome(const struct shot_result *result)
{
    tell_news(result);
    ui_say(shot_text(result->place));
    last_place = result->place;
    game_over = result->lost;
    i_won = my_turn;
    phase = SHOWING;
    next_at = *rb->current_tick + SHOW_TICKS;
    ui_redraw();
}

static void after_showing(void)
{
    bool hit = my_turn ? theirs.marks[last_place] != CHART_MISS
                       : fleet_ship_at(&mine, last_place) >= 0;
    if (game_over)
    {
        if (mp_is_local())
            mp_show_result(i_won ? BT_YOU_WON : BT_YOU_LOST,
                           i_won ? BT_SEA_COMPUTERS_SUNK
                                 : BT_SEA_COMPUTER_SANK, NULL, NULL);
        else
            mp_show_result(i_won ? BT_YOU_WON : BT_YOU_LOST,
                           i_won ? BT_SEA_THEIRS_SUNK : BT_SEA_YOURS_SUNK,
                           mp_other_name(), NULL);
        return;
    }
    if (!hit || mp_chosen(0) != 0)
        my_turn = !my_turn;
    next_turn();
}

static void send_result(const struct shot_result *result)
{
    uint8_t message[RESULT_SIZE] = {
        MESSAGE_RESULT, result->place, result->hit, result->sunk + 1,
        result->ship.place, result->ship.upright, result->lost,
    };

    mp_send(message, sizeof(message));
}

static void they_fire(int place)
{
    struct shot_result result;

    if (!fleet_take_shot(&mine, place, &result))
        return;
    if (mp_is_local())
        chart_enter(&computers_chart, &result);
    else
        send_result(&result);
    show_outcome(&result);
}

static void i_fire(int place)
{
    uint8_t message[2] = { MESSAGE_SHOT, place };
    struct shot_result result;

    if (phase != AIMING || theirs.marks[place] != CHART_UNKNOWN)
        return;
    phase = FIRED;
    last_place = place;
    if (!mp_is_local())
        mp_send(message, sizeof(message));
    else if (fleet_take_shot(&computers, place, &result)
             && chart_enter(&theirs, &result))
        show_outcome(&result);
}

/* ---- Messages ---- */

static void take_result(const uint8_t *data)
{
    struct shot_result result = {
        .place = data[1], .hit = data[2] != 0, .sunk = (int)data[3] - 1,
        .ship = { data[4], data[5] != 0 }, .lost = data[6] != 0,
    };

    if (phase == FIRED && result.place == last_place
        && chart_enter(&theirs, &result))
        show_outcome(&result);
}

static void broadside_message(const uint8_t *data, int size)
{
    if (size == 1 && data[0] == MESSAGE_READY)
    {
        they_are_ready = true;
        begin_if_ready();
        ui_redraw();
    }
    else if (size == 2 && data[0] == MESSAGE_SHOT)
        waiting_shot = data[1];
    else if (size == RESULT_SIZE && data[0] == MESSAGE_RESULT)
        take_result(data);
}

static void broadside_tick(void)
{
    bool due = *rb->current_tick - next_at >= 0;

    if (phase == SHOWING && due)
        after_showing();
    else if (phase == THEY_AIM && mp_is_local() && due)
        they_fire(chart_best_shot(&computers_chart, rb->rand));
    else if (phase == THEY_AIM && waiting_shot >= 0)
    {
        int place = waiting_shot;
        waiting_shot = -1;
        they_fire(place);
    }
}

static void broadside_begin(void)
{
    rb->srand(*rb->current_tick);
    fleet_place(&mine, rb->rand);
    fleet_place(&computers, rb->rand);
    chart_clear(&theirs);
    chart_clear(&computers_chart);
    they_are_ready = mp_is_local();
    waiting_shot = aim = picked = last_place = -1;
    game_over = false;
    news = 0;
    phase = PLACING;
}

/* ---- Drawing ---- */

/* Which square of the ship a place is */
static int square_of_ship(struct ship ship, int place)
{
    return (place - ship.place) / (ship.upright ? SEA_SIZE : 1);
}

static void draw_my_place(struct rect r, int place)
{
    int index = fleet_ship_at(&mine, place);

    if (index >= 0)
    {
        struct ship ship = mine.ships[index];
        draw_hull(r, index, ship, square_of_ship(ship, place),
                  fleet_is_sunk(&mine, index) ? ui_colors.outline
                  : index == picked ? ui_colors.accent : ui_colors.text_dim);
    }
    if (mine.shot[place])
    {
        if (index >= 0)
            draw_hit(r);
        else
            draw_miss(r);
    }
}

static void draw_sunk_ship(struct rect r, int place)
{
    for (int i = 0; i < SHIPS; i++)
        for (int square = 0; theirs.sunk[i] && square < ship_lengths[i];
             square++)
            if (ship_square(theirs.sunk_at[i], square) == place)
                draw_hull(r, i, theirs.sunk_at[i], square, ui_colors.outline);
}

static void draw_place(struct rect r, int place)
{
    if (shows_mine())
    {
        draw_my_place(r, place);
        return;
    }
    if (theirs.marks[place] == CHART_SUNK)
        draw_sunk_ship(r, place);
    if (theirs.marks[place] >= CHART_HIT)
        draw_hit(r);
    else if (theirs.marks[place] == CHART_MISS)
        draw_miss(r);
}

static int place_marks(int place)
{
    if (place == last_place)
        return MP_MARK_LAST;
    return place == aim ? MP_MARK_TARGET : 0;
}

/* For speech: what is there, or "" */
static void describe(int place, char *text, size_t size)
{
    static const char *const marks[] = {
        [CHART_UNKNOWN] = "", [CHART_MISS] = "Miss", [CHART_HIT] = "Hit",
        [CHART_SUNK] = "Sunk",
    };
    int index = shows_mine() ? fleet_ship_at(&mine, place) : -1;

    if (!shows_mine())
        rb->strlcpy(text, marks[theirs.marks[place]], size);
    else if (index >= 0)
        rb->snprintf(text, size, "Ship of %d%s%s", ship_lengths[index],
                     index == picked ? ", On" : "",
                     mine.shot[place] ? ", Hit" : "");
}

static const char *status(void)
{
    static char line[96];

    switch (phase)
    {
    case PLACING: return ui_tr(BT_SEA_YOUR_FLEET);
    case WAITING: return ui_tr(BT_SEA_WAITING);
    case AIMING:
    case FIRED:   return ui_tr(BT_SEA_YOUR_SHOT);
    default:
        if (my_turn)
            return ui_tr(BT_SEA_YOUR_SHOT);
        if (mp_is_local())
            return ui_tr(BT_SEA_COMPUTER_FIRES);
        rb->snprintf(line, sizeof(line), ui_tr(BT_SEA_THEY_FIRE),
                     mp_other_name());
        return line;
    }
}

static const char *advice(void)
{
    if (news)
        return news_text();
    if (phase == PLACING)
        return ui_tr(picked < 0 ? BT_SEA_PICK : BT_SEA_PLACE);
    if (phase == WAITING)
        return ui_tr(BT_SEA_THEY_PLACE);
    if (phase == AIMING && UI_TOUCH)
        return ui_tr(aim < 0 ? BT_SEA_SQUARE : BT_SEA_FIRE);
    return "";
}

static const char *short_advice(void)
{
    if (news)
        return ui_tr(BT_SEA_SHIP_SUNK);
    if (phase == PLACING)
        return ui_tr(picked < 0 ? BT_SEA_PICK_SHORT : BT_SEA_PLACE_SHORT);
    return phase == WAITING ? ui_tr(BT_SEA_THEY_PLACE_SHORT) : advice();
}

static void draw_placing_buttons(struct rect row)
{
    ui_buttons_in(row,
                  (struct ui_choice){ ui_tr(BT_SEA_SHUFFLE), UI_SECONDARY,
                                      ID_SHUFFLE },
                  (struct ui_choice){ ui_tr(BT_SEA_READY), UI_PRIMARY,
                                      ID_READY });
}

static void draw_sunk_state(struct rect r)
{
    bool sunk[SHIPS];

    for (int i = 0; i < SHIPS; i++)
        sunk[i] = shows_mine() ? fleet_is_sunk(&mine, i) : theirs.sunk[i];
    draw_fleet_state(r, sunk);
}

static void say_cursor(void)
{
    char piece[32] = "";

    describe(board.cursor, piece, sizeof(piece));
    mp_board_say_cursor(&board, piece);
}

static void broadside_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, status(), false);
    if (phase == PLACING)
        draw_placing_buttons(ui_cut_buttons(&area));
    else
        draw_sunk_state(rect_cut_bottom(&area, ui_metrics.text));
    ui_text(rect_cut_bottom(&area, ui_metrics.text + 2),
            ui_is_read() || ui_text_width(advice()) <= area.w ? advice()
                                                              : short_advice(),
            ui_colors.text, UI_CENTER);
    mp_board_draw(&board, area);
    if (ui_is_read())
        say_cursor();
}

/* ---- Placing the fleet ---- */

static void turn_ship(int index)
{
    struct ship ship = mine.ships[index];

    ship.upright = !ship.upright;
    if (fleet_ship_fits(&mine, index, ship))
        mine.ships[index] = ship;
    else
        ui_toast(ui_tr(BT_SEA_NO_TURN));
}

/* A ship is picked up, then put down with its end at the next choice */
static void choose_to_place(int place)
{
    int index = fleet_ship_at(&mine, place);
    struct ship ship;

    if (picked < 0 || (index >= 0 && index != picked))
    {
        picked = index;
        return;
    }
    if (index == picked)
    {
        turn_ship(picked);
        return;
    }
    ship = mine.ships[picked];
    ship.place = place;
    if (fleet_ship_fits(&mine, picked, ship))
    {
        mine.ships[picked] = ship;
        picked = -1;
    }
    else
        ui_toast(ui_tr(BT_SEA_NO_FIT));
}

static void get_ready(void)
{
    static const uint8_t message = MESSAGE_READY;

    picked = -1;
    phase = WAITING;
    if (!mp_is_local())
        mp_send(&message, 1);
    begin_if_ready();
}

/* ---- Keys and touch ---- */

/* A finger is too coarse to fire at the first touch: it aims, and the same
 * square again fires */
static void choose_to_fire(int place, bool by_touch)
{
    if (theirs.marks[place] != CHART_UNKNOWN)
        return;
    if (by_touch && place != aim)
        aim = place;
    else
        i_fire(place);
}

/* Down from the board's last row goes on to the buttons */
static bool leaves_board(const struct ui_event *event)
{
    return phase == PLACING && event->type == UI_KEY_DOWN
        && board.cursor / SEA_SIZE == 0;
}

static bool board_event(const struct ui_event *event)
{
    int chosen;

    if (ui_focus() != ID_BOARD && event->type != UI_ACTIVATE)
        return false;
    if (leaves_board(event))
    {
        ui_set_focus(ID_READY);
        ui_redraw();
        return true;
    }
    if (!mp_board_event(&board, event, &chosen))
        return false;
    if (chosen < 0)
        return true;
    if (phase == PLACING)
        choose_to_place(chosen);
    else if (phase == AIMING)
        choose_to_fire(chosen, event->type == UI_ACTIVATE);
    ui_redraw();
    return true;
}

static bool broadside_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_BACK || event->type == UI_KEY_MENU)
    {
        mp_ask_to_leave();
        return true;
    }
    if (board_event(event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_SHUFFLE)
    {
        fleet_place(&mine, rb->rand);
        picked = -1;
    }
    else if (event->target == ID_READY)
        get_ready();
    return true;
}

static void broadside_enter(void)
{
    ui_set_focus(phase == PLACING ? ID_READY : ID_BOARD);
}

static const struct ui_screen broadside_screen = {
    .name = "sea", .enter = broadside_enter, .draw = broadside_draw,
    .event = broadside_event, .tick = broadside_tick, .tick_hz = TICK_HZ,
    .grid = true, .keep_awake = true,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const ui_text_id after_hit[] = { BT_SEA_FIRE_AGAIN,
                                            BT_SEA_TAKE_TURNS };
    static const struct mp_game_option options[] = {
        { .label = BT_SEA_AFTER_HIT, .choices = after_hit,
          .count = ARRAYLEN(after_hit) },
    };
    static const struct mp_game game = {
        .id = "broadside", .version = 1, .texts = &bluetooth_texts,
        .title = BT_SEA, .help = BT_SEA_HELP,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &broadside_screen, .start = broadside_begin,
        .message = broadside_message, .computer_label = BT_PLAY_COMPUTER,
    };

    (void)parameter;
    return mp_run(&game);
}
