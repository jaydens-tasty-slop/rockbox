/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The puzzle's screen: a bar of buttons, the game's status line if it has
 * one, the puzzle, and the number keys in the games that need them. */
#include "touch.h"
#include "icon_bar.h"
#include "memory.h"
#include "lib/ui/ui_mirror.h"

#define ANIMATION_RATE 25       /* ticks a second while something moves */
#define CLOCK_RATE     4        /* ... while only the game's clock runs */
#define HOLD_RATE      20       /* ... to notice a finger held still */

#define BAR_HEIGHT     38
#define KEYS_HEIGHT    42
#define KEYS_IN_A_ROW  10       /* 24 px each at the least */
#define MAX_KEYS       36

enum {
    ID_BACK = 1, ID_UNDO, ID_REDO, ID_SECOND, ID_ERASE, ID_MAGNIFY, ID_MENU,
    ID_KEYS,
};

static struct rect bar, status_area, keys_area;

static const char *busy;                /* what is going on, NULL: nothing */
static bool start_menu_due = true;

/* ---- the number keys ---- */

static char keys[MAX_KEYS];
static int key_count;

static void load_keys(void)
{
    int count = 0;
    key_label *labels = have_puzzle ? midend_request_keys(puzzle, &count)
                                    : NULL;

    key_count = 0;
    for (int i = 0; i < count && key_count < MAX_KEYS; i++)
        if (labels[i].button != '\b')   /* that one is in the bar */
            keys[key_count++] = labels[i].button;
    if (labels)
        free_keys(labels, count);
}

static int key_rows(void)
{
    return (key_count + KEYS_IN_A_ROW - 1) / KEYS_IN_A_ROW;
}

static void draw_keys(void)
{
    int rows = key_rows(), columns = rows ? (key_count + rows - 1) / rows : 0;

    if (!rows)
        return;
    for (int i = 0; i < key_count; i++) {
        struct rect r = rect_cell(keys_area, i % columns, columns,
                                  i / columns, rows, 2);
        char label[2] = { keys[i], '\0' };
        int height = MIN(r.h, r.w * 3 / 2) / 2;

        ui_target(r, ID_KEYS + i);
        ui_fill_round(r, 6, ui_is_pressed(ID_KEYS + i) ||
                            ui_is_focused(ID_KEYS + i)
                            ? ui_colors.accent : ui_colors.surface);
        lettering(rect_mid_x(r), rect_mid_y(r) - height / 2, height, label,
                  ui_is_pressed(ID_KEYS + i) || ui_is_focused(ID_KEYS + i)
                  ? ui_colors.on_accent : ui_colors.text, UI_CENTER);
    }
}

/* ---- the bar ---- */

/* Returns the number of buttons */
static int bar_buttons(struct bar_button buttons[ID_KEYS])
{
    int count = 0;

    buttons[count++] = (struct bar_button){ ID_BACK, &picture_back };
    buttons[count++] = (struct bar_button){
        ID_UNDO, &picture_undo, .idle = !midend_can_undo(puzzle) };
    buttons[count++] = (struct bar_button){
        ID_REDO, &picture_redo, .idle = !midend_can_redo(puzzle) };
    if (game_input()->second)
        buttons[count++] = (struct bar_button){
            ID_SECOND, game_input()->second, .on = second_first };
    if (key_count)
        buttons[count++] = (struct bar_button){ ID_ERASE, &picture_erase };
    buttons[count++] = (struct bar_button){
        ID_MAGNIFY, &picture_magnify, .on = board.magnified };
    buttons[count++] = (struct bar_button){ ID_MENU, &picture_menu };
    return count;
}

static void draw_bar(void)
{
    struct bar_button buttons[ID_KEYS];
    int count = bar_buttons(buttons);

    icon_bar(bar, buttons, count);
}

/* ---- the layout ---- */

static void lay_out(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    int key_height = key_rows() * KEYS_HEIGHT;

    if (key_rows() > 1)
        key_height -= (key_rows() - 1) * 8;
    bar = rect_inset(rect_cut_top(&screen, BAR_HEIGHT), 2, 0);
    keys_area = rect_inset(rect_cut_bottom(&screen, key_height), 1, 1);
    status_area = midend_wants_statusbar(puzzle)
        ? rect_cut_top(&screen, ui_metrics.text + 2) : (struct rect){ 0 };
    board_layout(screen);
}

void board_screen_changed(void)
{
    finger_forget();
    load_keys();
    lay_out();
    palette_load();
    ui_redraw();
}

/* Back and its button stop long work as soon as they are down */
#define STOP_AREA ((struct rect){ 2, 0, MAX(LCD_WIDTH / 5, 44), BAR_HEIGHT })

static bool was_let_go;         /* the press that began it doesn't stop it */

/* A tap between two looks is only in the queue */
static bool taps_stop(const struct ui_event *event)
{
    return event->type == UI_TOUCH_TAP &&
           rect_contains(STOP_AREA, event->x, event->y);
}

bool board_screen_stop_asked(void)
{
    int point, buttons = rb->button_status_wdata(&point);
    bool pressed = buttons & BUTTON_BACK ||
        (buttons & BUTTON_TOUCHSCREEN &&
         rect_contains(STOP_AREA, point >> 16, point & 0xffff));

    if (!pressed)
        was_let_go = true;
    return (pressed && was_let_go) || ui_wants_away(taps_stop);
}

void board_screen_busy(const char *what)
{
    busy = what;
    was_let_go = false;
    if (what)
        ui_log("works: %s", what);
    else
        ui_log("works no more");
    if (what) {
        ui_redraw();
        ui_draw_now();
    }
}

void redraw_status(void)
{
    ui_redraw_rect(status_area);
}

/* ---- drawing ---- */

static void draw_status(void)
{
    char text[GAME_TEXT_SIZE];

    translate_game_text(text, status_text);
    ui_text(status_area, text, ui_colors.text_dim, UI_CENTER);
}

static void draw_buttons_and_puzzle(void)
{
    draw_bar();
    if (ui_visible(board.area)) {
        draw_puzzle();
        finger_puzzle_redrawn();
    }
    draw_keys();
}

static void board_draw(void)
{
    bool mirrored;

    if (busy)
        ui_message(ui_screen_area(), UI_ICON_NONE, busy,
                   ui_tr(PUZZLES_BACK_STOPS));
    else if (have_puzzle)
        draw_status();

    mirrored = ui_mirror_pause();
    if (busy)
        icon_bar(STOP_AREA, &(struct bar_button){ ID_BACK, &picture_back }, 1);
    else if (have_puzzle)
        draw_buttons_and_puzzle();
    ui_mirror_resume(mirrored);
}

/* ---- the game's clock ---- */

static bool clock_runs, clock_moves;
static long clock_tick;                 /* when it was last told the time */

static void set_rate(void)
{
    int rate = finger_wants_ticks() ? HOLD_RATE : 0;

    if (clock_runs)
        rate = MAX(rate, clock_moves ? ANIMATION_RATE : CLOCK_RATE);
    if (start_menu_due)
        rate = ANIMATION_RATE;
    ui_set_tick_rate(rate);
}

void set_game_clock(bool running)
{
    if (running && !clock_runs)
        clock_tick = *rb->current_tick;
    clock_runs = running;
}

static float seconds_passed;

static void pass_time(void)
{
    midend_timer(puzzle, seconds_passed);
}

static void tell_the_time(void)
{
    long now = *rb->current_tick;
    seconds_passed = (float)(now - clock_tick) / HZ;
    clock_tick = now;
    drawing_happened();
    if (!play(pass_time) && !have_puzzle)
        start_menu_due = true;
    clock_moves = drawing_happened();
}

#ifdef HAVE_KEYLOCK_SCREEN_OFF
/* The time that the player was locked isn't the puzzle's */
static void resumed(long ticks)
{
    clock_tick += ticks;
}
#endif

/* ---- playing ---- */

/* Something was used, but the whole screen need not be drawn for it */
static bool nothing_more_to_redraw(void)
{
    ui_redraw_rect((struct rect){ 0, 0, 0, 0 });
    return true;
}

static int last_status;

static void tell_the_outcome(void)
{
    int status = midend_status(puzzle);

    if (status != last_status && status != 0)
        ui_toast(ui_tr(status > 0 ? PUZZLES_SOLVED : PUZZLES_LOST));
    last_status = status;
}

/* The bar's Undo and Redo may look different now */
static void redraw_bar_if_changed(void)
{
    static bool could_undo, could_redo;
    bool can_undo = midend_can_undo(puzzle);
    bool can_redo = midend_can_redo(puzzle);

    if (can_undo != could_undo || can_redo != could_redo)
        ui_redraw_rect(bar);
    could_undo = can_undo;
    could_redo = can_redo;
}

static struct { int x, y, button; } sent;

static void process_key(void)
{
    midend_process_key(puzzle, sent.x, sent.y, sent.button);
    leave_memory_for_menus();
}

void send_to_game(int x, int y, int button)
{
    if (!have_puzzle)
        return;
    sent.x = x;
    sent.y = y;
    sent.button = button;
    play(process_key);
    if (!have_puzzle) {
        start_menu_due = true;
        return;
    }
    clock_moves = true;
    redraw_bar_if_changed();
    tell_the_outcome();
}

static void switch_second(void)
{
    char explanation[GAME_TEXT_SIZE];

    second_first = !second_first;
    /* the square that is selected now takes the other kind of number */
    if (game_input()->flags & GAME_PENCIL)
        finger_tap_again();
    rb->snprintf(explanation, sizeof(explanation), ui_tr(PUZZLES_TAP_IS_NOW),
                 ui_tr(second_first ? PUZZLES_TAP : PUZZLES_AS_USUAL));
    ui_toast(explanation);
    ui_redraw_rect(bar);
}

static void switch_magnified(void)
{
    if (board.magnified)
        board_show_all();
    else
        board_magnify(rect_mid_x(board.area), rect_mid_y(board.area));
    ui_redraw();
}

static bool activate(int id)
{
    switch (id) {
    case ID_BACK:
        game_menu(true);
        break;
    case ID_MENU:
        game_menu(false);
        break;
    case ID_UNDO:
        send_to_game(0, 0, UI_UNDO);
        return nothing_more_to_redraw();
    case ID_REDO:
        send_to_game(0, 0, UI_REDO);
        return nothing_more_to_redraw();
    case ID_ERASE:
        send_to_game(0, 0, '\b');
        return nothing_more_to_redraw();
    case ID_SECOND:
        switch_second();
        break;
    case ID_MAGNIFY:
        switch_magnified();
        break;
    default:
        if (id < ID_KEYS || id >= ID_KEYS + key_count)
            return false;
        send_to_game(0, 0, keys[id - ID_KEYS]);
        ui_set_focus(0);                /* with keys: back to the puzzle */
        return nothing_more_to_redraw();
    }
    return true;
}

/* ---- a game controller's or keyboard's keys ---- */

static bool on_number_keys;     /* the direction keys choose a number */

/* A magnified puzzle follows the game's own cursor */
static void show_cursor(void)
{
    int x, y, w, h;

    if (!have_puzzle || !board.magnified ||
        !midend_get_cursor_location(puzzle, &x, &y, &w, &h))
        return;
    struct rect cursor = { board.puzzle.x + x, board.puzzle.y + y, w, h };
    int right = rect_right(board.area) - rect_right(cursor);
    int bottom = rect_bottom(board.area) - rect_bottom(cursor);

    if (board_move(MAX(board.area.x - cursor.x, 0) + MIN(right, 0),
                   MAX(board.area.y - cursor.y, 0) + MIN(bottom, 0)))
        ui_redraw_rect(board.area);
}

/* Fifteen has no use for Select: show a hint, as the players with keys do */
static int select_does(void)
{
    return strcmp(thegame.name, "Fifteen") ? CURSOR_SELECT : 'h';
}

static bool controller_key(const struct ui_event *event)
{
    static const short moves[] = {
        [UI_KEY_UP] = CURSOR_UP, [UI_KEY_DOWN] = CURSOR_DOWN,
        [UI_KEY_LEFT] = CURSOR_LEFT, [UI_KEY_RIGHT] = CURSOR_RIGHT,
    };

    if (on_number_keys) {
        /* the library moves the focus, and Select activates it */
        if (event->type == UI_KEY_SELECT || event->type == UI_KEY_SELECT_LONG)
            on_number_keys = false;
        return false;
    }
    if (event->type == UI_KEY_SELECT && key_count) {
        on_number_keys = true;
        ui_set_focus(ID_KEYS);
        return true;
    }
    if (event->type == UI_KEY_SELECT)
        send_to_game(0, 0, select_does());
    else if (event->type == UI_KEY_SELECT_LONG)
        send_to_game(0, 0, CURSOR_SELECT2);
    else
        send_to_game(0, 0, moves[event->type]);
    show_cursor();
    return nothing_more_to_redraw();
}

/* ---- the screen ---- */

static bool board_event(const struct ui_event *event)
{
    bool used = false;

    switch (event->type) {
    case UI_TOUCH_DOWN:
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
        on_number_keys = false;
        used = finger_event(event) && nothing_more_to_redraw();
        break;
    case UI_ACTIVATE:
        used = activate(event->target);
        break;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
    case UI_KEY_SELECT:
    case UI_KEY_SELECT_LONG:
        used = have_puzzle && controller_key(event);
        break;
    case UI_KEY_MENU:
        game_menu(false);
        used = true;
        break;
    case UI_KEY_BACK:
        game_menu(true);
        used = true;
        break;
    default:
        break;
    }
    set_rate();
    return used;
}

/* A drag that starts on the puzzle is the puzzle's, also from the left
 * edge; Back is in the bar */
static bool board_owns_drag(int x, int y)
{
    return !busy && rect_contains(board.area, x, y) &&
           (board.magnified || game_input()->flags & GAME_DRAGS);
}

static void board_tick(void)
{
    if (start_menu_due) {
        start_menu_due = false;
        game_menu(true);
        if (have_puzzle)
            last_status = midend_status(puzzle);
    } else {
        finger_tick();
        if (clock_runs)
            tell_the_time();
    }
    set_rate();
}

static void board_enter(void)
{
    set_rate();
}

const struct ui_screen board_screen = {
    .name = "puzzle",
    .enter = board_enter,
    .draw = board_draw,
    .event = board_event,
    .tick = board_tick,
    .owns_drag = board_owns_drag,
    UI_PAUSES_LOCKED(ui_always, resumed)
};
