/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Go between two players, two on one player, or against the computer */
#define TEXTS_FOR_btgo
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "../multiplayer/mp_board.h"
#include "go_model.h"
#include "go_ai.h"
#include "go_save.h"
#include "plugintexts/bluetooth_english.h"

#define TICK_HZ         10
#define OUTBOX_MAX      8
#define THINK_AFTER_MS  400     /* the move just made shows first */
#define THINK_SLICE_MS  70      /* of each tick: the keys still answer */
#define MARK_THINK_MS   2000    /* the computer's look at the dead stones */
/* Move now plays once each point has had about a game */
#define HURRY_GAMES     (GO_AI_SIZE_MAX * GO_AI_SIZE_MAX)

/* The options, in the room's order */
enum { OPTION_BOARD, OPTION_KOMI, OPTION_HANDICAP, OPTION_THINKING };

/* The first byte of a message; points and counts follow, low byte first */
enum { MESSAGE_MOVE = 1, MESSAGE_PASS, MESSAGE_RESIGN, MESSAGE_MARK,
       MESSAGE_DONE, MESSAGE_RESUME };

enum { ID_BOARD = 1, ID_PASS, ID_DONE, ID_RESUME, ID_MOVE_NOW };

static const int sizes[] = { 9, 13, 19 };
static const int komi_halves[] = { 15, 13, 1 };     /* 7.5, 6.5, 0.5 */
static const int think_seconds[] = { 2, 5, 10 };

static struct go game;
static enum go_color my_color;  /* with a second player or the computer */
static uint8_t owner[GO_POINTS_MAX];    /* while marking: whose each point is */
static int ghost = -1;          /* a touch shows the stone before it's played */

/* Marking: both players agree on the same marks, counted by their changes */
static int marks_version, my_done = -1, their_done = -1;

static char result[12];         /* as go_save_sgf() takes it */
static int saved_moves;         /* 0: not saved as it stands */

static struct { uint8_t data[3]; int size; } outbox[OUTBOX_MAX];
static int outbox_count;

/* The computer: it thinks a slice of each tick from think_at on, until its
 * time is used or Move now. Marking, it looks at the dead stones instead. */
static long think_at;
static bool thinking, marking_look, hurry;
static bool computer_marked;    /* this marking's dead stones proposed */
static long think_used_ms;
static int think_games;

static void draw_stone(struct rect r, int point);
static int point_marks(int point);

static struct mp_board board = {
    .style = MP_BOARD_LINES, .id = ID_BOARD, .draw_piece = draw_stone,
    .marks = point_marks,
};

static long now_ms(void)
{
    return *rb->current_tick * (1000 / HZ);
}

static const char *color_name(enum go_color color)
{
    return color == GO_BLACK ? "Black" : "White";
}

static bool with_someone(void)
{
    return !mp_is_local();
}

static bool two_here(void)
{
    return mp_is_local() && !mp_against_computer();
}

static bool may_move(void)
{
    return !mp_is_over() && !game.marking
        && (two_here() || game.to_move == my_color);
}

/* The computer plays 9x9 only (go_ai.h) */
static int board_size(void)
{
    return mp_against_computer() ? GO_AI_SIZE_MAX
                                 : sizes[mp_chosen(OPTION_BOARD)];
}

static int komi(void)
{
    return komi_halves[mp_chosen(OPTION_KOMI)];
}

/* Black's stones before play: none, or 2 to 9 */
static int handicap(void)
{
    int choice = mp_chosen(OPTION_HANDICAP);

    return choice ? choice + 1 : 0;
}

/* ---- Messages ---- */

static void send_waiting(void)
{
    while (outbox_count > 0 && mp_send(outbox[0].data, outbox[0].size))
    {
        outbox_count--;
        rb->memmove(&outbox[0], &outbox[1], outbox_count * sizeof(outbox[0]));
    }
}

static void send(int type, int value, bool has_value)
{
    if (!with_someone() || outbox_count == OUTBOX_MAX)
        return;
    outbox[outbox_count].data[0] = type;
    outbox[outbox_count].data[1] = value & 0xFF;
    outbox[outbox_count].data[2] = value >> 8 & 0xFF;
    outbox[outbox_count++].size = has_value ? 3 : 1;
    send_waiting();
}

/* ---- The end ---- */

static void stop_thinking(void);

/* Ids of texts; `first` and `second` go in the one that says why */
static void finish(int words, int why, const char *first, const char *second)
{
    stop_thinking();
    saved_moves = 0;
    mp_show_result_soon(words, why, first, second);
}

static int winner_words(enum go_color winner)
{
    if (two_here())
        return winner == GO_BLACK ? BT_GO_BLACK_WON : BT_GO_WHITE_WON;
    if (winner == my_color)
        return BT_YOU_WON;
    return mp_against_computer() ? BT_COMPUTER_WON : BT_YOU_LOST;
}

/* Points in halves, komi with White's */
static void score_halves(int *black, int *white)
{
    go_score(&game, black, white, NULL);
    *black *= 2;
    *white = *white * 2 + komi();
}

static void half_text(int halves, char *text, int size)
{
    rb->snprintf(text, size, halves % 2 ? "%d.5" : "%d", halves / 2);
}

static void count_up(void)
{
    char black_text[8], white_text[8], margin[8];
    int black, white;

    score_halves(&black, &white);
    half_text(black, black_text, sizeof(black_text));
    half_text(white, white_text, sizeof(white_text));
    half_text(black > white ? black - white : white - black, margin,
              sizeof(margin));
    rb->snprintf(result, sizeof(result), "%c+%s", black > white ? 'B' : 'W',
                 margin);
    finish(winner_words(black > white ? GO_BLACK : GO_WHITE), BT_GO_COUNT,
           black_text, white_text);
}

static void resigned(enum go_color loser, bool me)
{
    int why;

    if (me)
        why = BT_YOU_RESIGNED;
    else if (with_someone())
        why = BT_THEY_RESIGNED;
    else
        why = loser == GO_BLACK ? BT_GO_BLACK_RESIGNED : BT_GO_WHITE_RESIGNED;
    rb->strlcpy(result, loser == GO_WHITE ? "B+R" : "W+R", sizeof(result));
    finish(winner_words(go_other(loser)), why, mp_other_name(), NULL);
}

/* ---- Saving ---- */

static bool can_save(void)
{
    return game.moves > 0 && game.moves <= GO_MOVES_MAX
        && saved_moves != game.moves;
}

/* Behind the others in the file that Go Games shows */
static void save_game(void)
{
    const char *black, *white;
    char komi_text[8];

    half_text(komi(), komi_text, sizeof(komi_text));
    mp_record_names(my_color == GO_BLACK, "Black", "White", &black, &white);
    if (mp_tell_recorded(go_save_sgf(&game, komi_text, black, white, result),
                         BT_GO_SAVED))
        saved_moves = game.moves;
}

/* ---- The computer ---- */

static void boost(bool on)
{
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    static bool boosted;

    if (on != boosted)
        rb->cpu_boost(on);
    boosted = on;
#else
    (void)on;
#endif
}

static void stop_thinking(void)
{
    think_at = 0;
    thinking = marking_look = hurry = false;
    boost(false);
}

/* Its turn, or the marking: it starts once the screen has shown the change */
static void computer_next(void)
{
    if (!mp_against_computer() || mp_is_over() || thinking || think_at)
        return;
    if (game.marking ? !computer_marked : game.to_move != my_color)
        think_at = now_ms() + THINK_AFTER_MS;
}

static void start_thinking(void)
{
    think_at = 0;
    think_used_ms = 0;
    think_games = 0;
    thinking = go_ai_begin(&game, komi(), mp_seed() + game.moves);
    marking_look = thinking && game.marking;
    boost(thinking);
    ui_redraw();
}

static void play_point(int point);
static void pass(void);
static void after_change(void);

/* Marks the groups most of its games took */
static void mark_dead(void)
{
    uint8_t dead[GO_POINTS_MAX];
    bool any = false;

    computer_marked = true;
    go_ai_dead(dead);
    for (int point = 0; point < game.size * game.size; point++)
        if (dead[point] && !game.dead[point])
        {
            go_toggle_dead(&game, point);
            any = true;
        }
    marks_version++;
    /* the help says how to change them */
    ui_toast(ui_tr(any ? BT_GO_DEAD_MARKED : BT_GO_NONE_DEAD));
    after_change();
}

static void computer_moves(void)
{
    int point;

    if (marking_look)
    {
        stop_thinking();
        mark_dead();
        return;
    }
    point = go_ai_choice();
    stop_thinking();
    ui_log("go: computer %d after %d games", point, think_games);
    if (point == GO_PASS)
    {
        ui_toast(ui_tr(BT_GO_COMPUTER_PASSES));
        pass();
    }
    else
        play_point(point);
}

/* One tick's slice; it plays when its time is used */
static void think_some(void)
{
    long start = *rb->current_tick;
    long end = start + THINK_SLICE_MS * HZ / 1000;
    long limit = marking_look ? MARK_THINK_MS
                 : think_seconds[mp_chosen(OPTION_THINKING)] * 1000L;

    while (TIME_BEFORE(*rb->current_tick, end))
        think_games = go_ai_think(1);
    think_used_ms += (*rb->current_tick - start) * (1000 / HZ);
    if (think_used_ms >= limit || (hurry && think_games >= HURRY_GAMES))
        computer_moves();
}

/* Move now: as soon as it has played enough games to choose */
static void move_now(void)
{
    if ((thinking || think_at) && !game.marking)
        hurry = true;
}

/* ---- Playing ---- */

static void after_change(void)
{
    ghost = -1;
    if (game.marking)
        go_score(&game, &(int) { 0 }, &(int) { 0 }, owner);
    computer_next();
    ui_redraw();
}

/* "Black, D4" */
static void say_move(int point)
{
    char place[8], text[24];

    if (!ui_speaks())
        return;
    mp_board_place_name(&board, point, place);
    rb->snprintf(text, sizeof(text), "%s, %s", color_name(game.to_move), place);
    ui_say(text);
}

static void play_point(int point)
{
    ui_log("go: stone at %d", point);
    say_move(point);
    go_play(&game, point);
    after_change();
}

static void pass(void)
{
    ui_log("go: pass");
    go_pass(&game);
    if (game.marking)
    {
        marks_version = 0;
        my_done = their_done = -1;
        computer_marked = false;
        if (!mp_against_computer())  /* it marks them first */
            ui_toast(ui_tr(BT_GO_MARK));
    }
    after_change();
}

static void toggle(int point)
{
    go_toggle_dead(&game, point);
    marks_version++;
    after_change();
}

static void agree(void)
{
    my_done = marks_version;
    send(MESSAGE_DONE, marks_version, true);
    if (!with_someone() || their_done == marks_version)
        count_up();
    ui_redraw();
}

static void resume(void)
{
    stop_thinking();
    go_resume(&game);
    after_change();
}

/* A new game or one kept on this player, at its position in `game` */
static void set_up(void)
{
    stop_thinking();
    board.columns = board.rows = game.size;
    my_color = mp_moves_first() ? GO_BLACK : GO_WHITE;
    ui_log("go: my colour %d", my_color);
    board.turned = with_someone() && my_color == GO_WHITE;
    result[0] = '\0';
    saved_moves = 0;
    ghost = -1;
    marks_version = 0;
    my_done = their_done = -1;
    outbox_count = 0;
    mp_board_set_cursor(&board, game.size * game.size / 2);
    computer_next();
}

static void begin(void)
{
    go_start(&game, board_size());
    go_handicap(&game, handicap());
    set_up();
}

/* Continue: a game left on this player (mp_lobby.h) */
static bool save(void)
{
    return game.moves > 0 && !game.marking;
}

static bool restore(void)
{
    if (!go_valid(&game) || game.marking || game.size != board_size())
        return false;
    ui_log("go: continued at move %d", game.moves);
    set_up();
    return true;
}

static int point_in(const uint8_t *data)
{
    return data[1] | data[2] << 8;
}

static void take_message(const uint8_t *data, int size)
{
    bool theirs = game.to_move != my_color;

    if (mp_is_over() || size < 1)
        return;
    if (data[0] == MESSAGE_RESIGN && size == 1)
        resigned(go_other(my_color), false);
    else if (data[0] == MESSAGE_MOVE && size == 3 && theirs && !game.marking
             && go_check(&game, point_in(data)) == GO_LEGAL)
        play_point(point_in(data));
    else if (data[0] == MESSAGE_PASS && size == 1 && theirs && !game.marking)
        pass();
    else if (data[0] == MESSAGE_MARK && size == 3 && game.marking
             && point_in(data) < game.size * game.size)
        toggle(point_in(data));
    else if (data[0] == MESSAGE_DONE && size == 3 && game.marking)
    {
        their_done = point_in(data);
        if (their_done == marks_version && my_done == marks_version)
            count_up();
    }
    else if (data[0] == MESSAGE_RESUME && size == 1 && game.marking)
        resume();
    else
        ui_log("go: message %d (%d bytes) not taken", data[0], size);
    ui_redraw();
}

/* ---- Choosing ---- */

static void say_why(enum go_legality legality)
{
    if (legality == GO_SUICIDE)
        ui_toast(ui_tr(BT_GO_NO_LIBERTIES));
    else if (legality == GO_REPEATS)
        ui_toast(ui_tr(BT_GO_KO));
}

static void choose(int point, bool by_touch)
{
    enum go_legality legality;

    if (mp_is_over())
        return;
    if (game.marking)
    {
        if (game.point[point] == GO_EMPTY)
            return;
        send(MESSAGE_MARK, point, true);
        toggle(point);
        return;
    }
    if (!may_move())
        return;
    legality = go_check(&game, point);
    if (legality != GO_LEGAL)
    {
        say_why(legality);
        return;
    }
    /* small points are easy to miss: a touch shows the stone first */
    if (by_touch && board.cell < ui_metrics.target && ghost != point)
    {
        ghost = point;
        ui_redraw();
        return;
    }
    send(MESSAGE_MOVE, point, true);
    play_point(point);
}

static void my_pass(void)
{
    if (!may_move())
        return;
    send(MESSAGE_PASS, 0, false);
    pass();
}

static void my_resignation(void)
{
    if (!ui_confirm(ui_tr(BT_ASK_RESIGN)))
        return;
    send(MESSAGE_RESIGN, 0, false);
    resigned(two_here() ? game.to_move : my_color, !two_here());
}

static void my_resume(void)
{
    send(MESSAGE_RESUME, 0, false);
    resume();
}

/* ---- Drawing ---- */

static int point_marks(int point)
{
    return point == game.last && !game.marking ? MP_MARK_LAST : 0;
}

static ui_color stone_color(enum go_color color)
{
    return color == GO_BLACK ? mp_board_dark_piece() : mp_board_light_piece();
}

static void draw_owner(struct rect r, int point)
{
    int side = MAX(2, r.w / 4);

    if (owner[point] == GO_EMPTY)
        return;
    ui_fill(rect_centered(r, side, side), stone_color(owner[point]));
}

static void draw_stone(struct rect r, int point)
{
    enum go_color color = game.point[point];
    int radius = MAX(2, r.w * 47 / 100), x = rect_mid_x(r), y = rect_mid_y(r);
    bool shown_ghost = point == ghost
        || (point == board.cursor && may_move() && ui_is_focused(ID_BOARD)
            && !UI_TOUCH);

    if (color == GO_EMPTY)
    {
        if (game.marking)
            draw_owner(r, point);
        else if (shown_ghost && go_check(&game, point) == GO_LEGAL)
            ui_circle_alpha(x, y, radius, stone_color(game.to_move), 110);
        return;
    }
    if (game.marking && game.dead[point])
    {
        ui_circle_alpha(x, y, radius, stone_color(color), 90);
        draw_owner(r, point);
        return;
    }
    ui_circle(x, y, radius, ui_mix(stone_color(color), color == GO_BLACK
                                   ? 0xFFFFFF : 0x000000, 35));
    ui_circle(x, y, radius - 1, stone_color(color));
}

/* For speech: what is there, or "" */
static void describe(int point, char *text, size_t size)
{
    enum go_color color = game.point[point];

    if (color != GO_EMPTY)
        rb->snprintf(text, size, "%s%s", color_name(color),
                     game.marking && game.dead[point] ? ", Off" : "");
}

static void status_text(char *text, int size)
{
    char black_text[8], white_text[8];
    int black, white, whose;

    if (mp_is_over())
        rb->strlcpy(text, mp_headline(), size);
    else if (marking_look)
        rb->strlcpy(text, ui_tr(BT_GO_COUNTING), size);
    else if (thinking || think_at)
        rb->strlcpy(text, ui_tr(hurry ? BT_GO_MOVING : BT_THINKING), size);
    else if (game.marking)
    {
        score_halves(&black, &white);
        half_text(black, black_text, sizeof(black_text));
        half_text(white, white_text, sizeof(white_text));
        /* the count so far; the help tells how dead stones are marked */
        ui_format(text, size, ui_tr(my_done == marks_version
                                    ? BT_GO_DONE_COUNT : BT_GO_COUNT),
                  black_text, white_text);
    }
    else if (with_someone() && game.to_move != my_color)
        rb->snprintf(text, size, ui_tr(BT_THEIR_MOVE), mp_other_name());
    else
    {
        bool passed = game.last == GO_PASS && game.moves;

        if (two_here())
            whose = game.to_move == GO_BLACK
                ? passed ? BT_GO_PASSED_BLACK : BT_GO_BLACK_TO_MOVE
                : passed ? BT_GO_PASSED_WHITE : BT_GO_WHITE_TO_MOVE;
        else
            whose = my_color == GO_BLACK
                ? passed ? BT_GO_PASSED_YOU_BLACK : BT_GO_YOU_BLACK
                : passed ? BT_GO_PASSED_YOU_WHITE : BT_GO_YOU_WHITE;
        rb->strlcpy(text, ui_tr(whose), size);
    }
}

static void draw_buttons(struct rect row)
{
    if (game.marking)
        ui_buttons_in(row,
                      (struct ui_choice){ ui_tr(BT_GO_RESUME), UI_SECONDARY,
                                          ID_RESUME },
                      (struct ui_choice){ ui_tr(BT_GO_DONE), UI_PRIMARY,
                                          ID_DONE });
    else if ((thinking || think_at) && !game.marking)
        ui_button(row, ui_tr(BT_GO_MOVE_NOW), UI_SECONDARY, ID_MOVE_NOW);
    else
        ui_button(row, ui_tr(BT_GO_PASS), UI_SECONDARY, ID_PASS);
}

static void say_cursor(void)
{
    char piece[32] = "";

    describe(board.cursor, piece, sizeof(piece));
    mp_board_say_cursor(&board, piece);
}

static void play_draw(void)
{
    struct rect area = ui_screen_area();
    char text[96];

    if (UI_TOUCH)
    {
        ui_header(&area, ui_tr(BT_GO), true);
        draw_buttons(ui_cut_buttons(&area));
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    status_text(text, sizeof(text));
    ui_text(rect_cut_top(&area, ui_metrics.text), text,
            may_move() || game.marking ? ui_colors.text : ui_colors.text_dim,
            UI_CENTER);
    rect_cut_top(&area, ui_metrics.gap / 2);
    mp_board_draw(&board, area);
    if (ui_is_read())
        say_cursor();
}

/* ---- Events ---- */

enum { MENU_PASS, MENU_MOVE_NOW, MENU_RESIGN, MENU_DONE, MENU_RESUME,
       MENU_SAVE, MENU_LEAVE };

static void game_menu(void)
{
    static const ui_text_id names[] = {
        [MENU_PASS] = BT_GO_PASS, [MENU_MOVE_NOW] = BT_GO_MOVE_NOW,
        [MENU_RESIGN] = BT_RESIGN, [MENU_DONE] = BT_GO_DONE,
        [MENU_RESUME] = BT_GO_RESUME_PLAY, [MENU_SAVE] = BT_SAVE_GAME,
        [MENU_LEAVE] = BT_LEAVE_GAME,
    };
    const char *entries[4];
    int actions[4], count = 0, choice;

    if (!mp_is_over())
    {
        actions[count++] = game.marking ? MENU_DONE
                           : thinking || think_at ? MENU_MOVE_NOW : MENU_PASS;
        actions[count++] = game.marking ? MENU_RESUME : MENU_RESIGN;
    }
    if (can_save())
        actions[count++] = MENU_SAVE;
    actions[count++] = MENU_LEAVE;
    for (int i = 0; i < count; i++)
        entries[i] = ui_tr(names[actions[i]]);
    if (!mp_is_local())
        mp_away();              /* the menu stops the polling */
    choice = ui_choose(ui_tr(BT_GO), entries, count, -1);
    switch (choice < 0 ? choice : actions[choice])
    {
    case MENU_PASS:
        my_pass();
        break;
    case MENU_MOVE_NOW:
        move_now();
        break;
    case MENU_RESIGN:
        my_resignation();
        break;
    case MENU_DONE:
        agree();
        break;
    case MENU_RESUME:
        my_resume();
        break;
    case MENU_SAVE:
        save_game();
        break;
    case MENU_LEAVE:
        mp_ask_to_leave();
        break;
    }
    ui_redraw();
}

static bool play_event(const struct ui_event *event)
{
    int chosen;

    switch (event->type)
    {
    case UI_KEY_MENU:
    case UI_KEY_SELECT_LONG:
    case UI_KEY_BACK:
        game_menu();
        return true;
    case UI_ACTIVATE:
        if (event->target == ID_PASS)
            my_pass();
        else if (event->target == ID_DONE)
            agree();
        else if (event->target == ID_RESUME)
            my_resume();
        else if (event->target == ID_MOVE_NOW)
            move_now();
        if (event->target != ID_BOARD)
            return true;
        break;
    default:
        break;
    }
    if (!mp_board_event(&board, event, &chosen))
        return false;
    if (chosen >= 0)
        choose(chosen, event->type == UI_ACTIVATE);
    else if (ghost >= 0)
        ghost = -1;             /* the keys moved on */
    return true;
}

static void play_tick(void)
{
    send_waiting();
    if (think_at && TIME_AFTER(now_ms(), think_at))
        start_thinking();
    else if (thinking)
        think_some();
}

static void play_enter(void)
{
    ui_set_focus(ID_BOARD);
}

static const struct ui_screen play_screen = {
    .name = "go", .enter = play_enter, .draw = play_draw, .event = play_event,
    .tick = play_tick, .tick_hz = TICK_HZ, .grid = true, .keep_awake = true,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const char *const size_names[] = { "9 x 9", "13 x 13", "19 x 19" };
    static const char *const komi_names[] = { "7.5", "6.5", "0.5" };
    static const char *const thinking_names[] = { "2 s", "5 s", "10 s" };
    static const char *const handicap_names[] = { NULL, "2", "3", "4", "5",
                                                  "6", "7", "8", "9" };
    static const ui_text_id no_handicap[ARRAYLEN(handicap_names)] = {
        BT_GO_NO_HANDICAP,
    };
    static const struct mp_game_option options[] = {
        [OPTION_BOARD] = { .label = BT_GO_BOARD, .signs = size_names,
                           .count = ARRAYLEN(size_names), .initial = 0,
                           .players_only = true },   /* see board_size() */
        [OPTION_KOMI] = { .label = BT_GO_KOMI, .signs = komi_names,
                          .count = ARRAYLEN(komi_names), .initial = 0 },
        [OPTION_HANDICAP] = { .label = BT_GO_HANDICAP, .choices = no_handicap,
                              .signs = handicap_names,
                              .count = ARRAYLEN(handicap_names),
                              .initial = 0 },
        [OPTION_THINKING] = { .label = BT_GO_THINKS, .signs = thinking_names,
                              .count = ARRAYLEN(thinking_names), .initial = 1,
                              .computer_only = true },
    };
    static const struct mp_game game_info = {
        .id = "go", .version = 2, .texts = &bluetooth_texts,
        .title = BT_GO, .help = BT_GO_HELP,
        .options = options, .option_count = ARRAYLEN(options),
        .play = &play_screen, .start = begin, .message = take_message,
        .ended = stop_thinking,
        .saved = &game, .saved_size = sizeof(game),
        .save = save, .restore = restore,
        .can_record = can_save, .record = save_game,
        .local_label = BT_TWO_HERE,
        .computer_label = BT_PLAY_COMPUTER,
    };

    (void)parameter;
    return mp_run(&game_info);
}
