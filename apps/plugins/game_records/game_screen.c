/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game: the board after some of its moves, and what is said about them.
 * The game is read while its screen shows already. */
#include "records.h"
#include "lang.h"

enum { ID_BOARD = RECORDS_BOARD_ID, ID_TEXT, ID_START, ID_PREVIOUS, ID_CHOICE,
       ID_NEXT, ID_END };

#define BUTTON_HEIGHT   (ui_metrics.target - ui_metrics.gap / 2)
#define RUN_HZ          6       /* moves a second while held */
#define LARGE_BOARD     13      /* rows */
#define NO_GOAL         (-1)
#define THE_END         INT_MAX

static int number;              /* the game's, from 0 */
static int position;
static int running;             /* held: -1 backwards, 1 forwards */
static int goal;                /* go there as soon as it is read */
static bool said_keys;
static struct records_texts texts;

/* What the layout depends on: it changes only when all is read, with the
 * whole screen drawn again */
static bool has_long_texts, has_choices;

/* ---- Where things are ---- */

struct layout { struct rect names, board, moves, caption, buttons; };

/* What is said below the board: the move, and a line or two of caption. A
 * comment or a problem needs more; on a tight touch screen the board needs the
 * room more, and a tap shows the rest. A large board needs the room of a line:
 * the caption may have to go behind the move. */
static int caption_lines(void)
{
    int lines = !UI_TOUCH || (!UI_TIGHT_TOUCH && has_long_texts) ? 2 : 1;

    return records_app->board->rows > LARGE_BOARD ? lines - 1 : lines;
}

/* The board gets what the text leaves */
static struct layout make_layout(void)
{
    const struct mp_board *board = records_app->board;
    struct rect area = ui_screen_area();
    int text_height = ui_metrics.text + ui_metrics.gap / 4, cell;
    struct layout layout;

    for (int i = 0; i < caption_lines(); i++)       /* a wrapped line's */
        text_height += i ? ui_metrics.text * 9 / 8 : ui_metrics.text;

    layout.names = rect_cut_top(&area, UI_SMALL ? ui_metrics.text + 1
                                                : ui_metrics.header);
    layout.buttons = rect_cut_bottom(&area, UI_TOUCH ? BUTTON_HEIGHT : 0);
    if (UI_TOUCH)
        rect_cut_bottom(&area, ui_metrics.gap / 2);
    cell = MIN(area.w / board->columns, (area.h - text_height) / board->rows);
    layout.board = rect_cut_top(&area, board->rows * cell);
    rect_cut_top(&area, ui_metrics.gap / 4);
    layout.moves = rect_cut_top(&area, ui_metrics.text);
    layout.caption = area;
    return layout;
}

static void make_texts(void)
{
    texts.room = make_layout().moves.w - ui_text_width(" ");
    texts.earlier[0] = texts.latest[0] = '\0';
    texts.spoken[0] = texts.caption[0] = '\0';
    texts.has_comment = false;
    records_app->write_texts(position, &texts);
}

/* ---- Moving ---- */

static void set_position(int target)
{
    position = target;
    records_app->set_position(position);
}

static void go_to(int target)
{
    static uint16_t before[RECORDS_PLACES_MAX];
    struct mp_board *board = records_app->board;
    int places = board->columns * board->rows;
    struct layout layout = make_layout();

    target = ui_clamp(target, 0, records_app->last_position());
    if (target == position)
        return;
    for (int i = 0; i < places; i++)
        before[i] = records_app->place_look(i);
    set_position(target);
    for (int i = 0; i < places; i++)
        if (records_app->place_look(i) != before[i])
            mp_board_redraw_place(board, i);
    ui_redraw_rect(rect_union(layout.moves, layout.caption));
    if (records_app->taken)
        ui_redraw_rect(layout.names);
    if (has_choices)
        ui_redraw_rect(layout.buttons);
}

static void set_tick_rate(void)
{
    ui_set_tick_rate(!records_app->is_read() ? RECORDS_WORK_HZ
                     : running ? RUN_HZ : 0);
}

static void run(int direction)
{
    running = direction;
    set_tick_rate();
}

static void go_to_end(void)
{
    goal = records_app->is_read() ? NO_GOAL : THE_END;
    go_to(records_app->last_position());
}

/* ---- Opening ---- */

static void settle_layout(void)
{
    has_long_texts = records_app->has_long_texts();
    has_choices = records_app->choice && records_app->choice(0);
}

void records_game_open(int index)
{
    number = index;
    position = running = 0;
    goal = NO_GOAL;
    has_long_texts = has_choices = false;
    records_app->game_start(records_app->index->starts[index]);
    if (records_app->is_read())         /* there is nothing to read in it */
        settle_layout();
    records_app->set_position(0);
}

void records_go_to(int target)
{
    if (records_app->is_read())
        go_to(target);
    else
        goal = target;
    set_tick_rate();
}

static void read_on(void)
{
    long start = *rb->current_tick;
    int target;

    while (!records_app->is_read() && !records_time_is_up(start))
        records_app->game_step();
    if (goal != NO_GOAL && records_app->last_position() >= goal)
    {
        target = goal;
        goal = NO_GOAL;
        go_to(target);
    }
    if (!records_app->is_read())
        return;
    settle_layout();
    /* also where it is already: the end is known only now */
    set_position(goal == NO_GOAL ? position
                 : MIN(goal, records_app->last_position()));
    goal = NO_GOAL;
    ui_log("game %d: %d moves", number, records_app->last_position());
    ui_redraw();
}

static void game_tick(void)
{
    if (!records_app->is_read())
        read_on();
    else if (running)
        go_to(position + running);
    set_tick_rate();
}

static void game_enter(void)
{
    running = 0;
    records_app->name_colors();
    if (!UI_TOUCH && !said_keys)
        ui_toast(ui_tr(RECORDS_RIGHT_NEXT));
    said_keys = true;
}

/* ---- Drawing ---- */

static void draw_piece(int x, int y, int radius, int side)
{
    ui_circle(x, y, radius, ui_colors.text_dim);
    ui_circle(x, y, radius - 1,
              side ? mp_board_dark_piece() : mp_board_light_piece());
}

/* How many of the other's pieces the player has taken */
static void draw_taken(struct rect *r, int side)
{
    int taken = records_app->taken && !UI_SMALL ? records_app->taken(side) : 0;
    int radius = ui_metrics.text / 4;
    char digits[12];
    struct rect dot;

    if (taken == 0)
        return;
    rb->snprintf(digits, sizeof(digits), "%d", taken);
    ui_text(rect_cut_right(r, ui_text_width(digits)), digits,
            ui_colors.text_dim, UI_RIGHT);
    rect_cut_right(r, ui_metrics.gap / 2);
    dot = rect_cut_right(r, 2 * radius);
    draw_piece(dot.x + radius, rect_mid_y(dot), radius, !side);
    rect_cut_right(r, ui_metrics.gap / 2);
}

static void draw_name(struct rect r, int side)
{
    char name[64];
    int radius = ui_metrics.text / 4;
    struct rect dot = rect_cut_left(&r, 2 * radius + ui_metrics.gap);

    draw_piece(dot.x + radius, rect_mid_y(dot), radius, side);
    draw_taken(&r, side);
    records_app->read_name(side, name, sizeof(name));
    ui_text(r, name, ui_colors.text, UI_LEFT);
}

/* With touch one above the other between the buttons, as they sit at the
 * board; with keys side by side, who begins on the left */
static void draw_names(struct rect r)
{
    int first = records_app->dark_begins ? 1 : 0;

    if (UI_TOUCH)
    {
        struct rect bar = rect_inset(r, ui_metrics.target + ui_metrics.gap / 2,
                                     0);
        struct rect area = { r.x, r.y, r.w, r.h };
        int top = records_app->board->turned ? 0 : 1;

        ui_header(&area, "", true);
        if (bar.h < 2 * ui_metrics.text && ui_has_large_font())
        {
            draw_name(rect_column(bar, 0, 2, ui_metrics.gap), first);
            draw_name(rect_column(bar, 1, 2, ui_metrics.gap), !first);
            return;
        }
        bar = rect_centered(bar, bar.w, MIN(bar.h, 2 * ui_metrics.text + 2));
        draw_name(rect_row(bar, 0, 2, 0), top);
        draw_name(rect_row(bar, 1, 2, 0), !top);
        return;
    }
    if (!UI_SMALL)                  /* inside a rounded screen's corners */
        r = rect_inset(r, r.h / 2, 0);
    draw_name(rect_column(r, 0, 2, ui_metrics.gap), first);
    draw_name(rect_column(r, 1, 2, ui_metrics.gap), !first);
}

static void draw_moves(struct rect r, bool has_more)
{
    bool mirrored = ui_mirrored;

    if (position > 0 && records_app->has_notation)
        ui_mirror_pause();
    if (has_more)
        ui_icon(rect_cut_right(&r, r.h), UI_ICON_FORWARD, ui_colors.text_dim);
    if (texts.earlier[0])
    {
        ui_text(r, texts.earlier, ui_colors.text_dim, UI_LEFT);
        rect_cut_left(&r, ui_text_width(texts.earlier) + ui_text_width(" "));
    }
    ui_text(r, texts.latest, position > 0 ? ui_colors.accent
                                          : ui_colors.text_dim, UI_LEFT);
    if (caption_lines() == 0)
    {
        rect_cut_left(&r, ui_text_width(texts.latest) + ui_metrics.gap);
        ui_text(r, texts.caption, ui_colors.text_dim, UI_LEFT);
    }
    ui_mirror_resume(mirrored);
}

static void draw_choice(struct rect r)
{
    const char *label = records_app->choice(position);

    if (label && label[0])
        ui_button(r, label, UI_SECONDARY, ID_CHOICE);
}

static void draw_buttons(struct rect r)
{
    static const struct { uint8_t icon, id; } buttons[] = {
        { UI_ICON_PREVIOUS, ID_START }, { UI_ICON_BACK, ID_PREVIOUS },
        { UI_ICON_FORWARD, ID_NEXT }, { UI_ICON_NEXT, ID_END },
    };
    int columns = has_choices ? 5 : 4;
    bool mirrored;

    if (!UI_TOUCH)
        return;
    /* along the moves, as a tape's: the same way in every language */
    mirrored = ui_mirror_pause();
    for (int i = 0; i < 4; i++)
        ui_icon_button(rect_column(r, has_choices && i > 1 ? i + 1 : i,
                                   columns, ui_metrics.gap),
                       buttons[i].icon,
                       buttons[i].id == ID_NEXT ? UI_PRIMARY : UI_SECONDARY,
                       buttons[i].id);
    if (has_choices)
        draw_choice(rect_column(r, 2, columns, ui_metrics.gap));
    ui_mirror_resume(mirrored);
}

/* For speech: the last move, then a comment or how it ended. The line on the
 * screen repeats the moves before it. */
static void name_position(void)
{
    int before = rb->strlen(texts.spoken) - rb->strlen(texts.caption);
    char name[sizeof(texts.spoken) + sizeof(texts.caption)];

    rb->strlcpy(name, texts.spoken, sizeof(name));
    if (before < 0 || rb->strcmp(texts.spoken + before, texts.caption))
    {
        if (name[0])
            rb->strlcat(name, "; ", sizeof(name));
        rb->strlcat(name, texts.caption, sizeof(name));
    }
    ui_name(UI_ID_SCREEN, name);
    ui_name(ID_BOARD, name);
    ui_name(ID_TEXT, name);
}

static void draw_caption(struct rect r)
{
    ui_color color = texts.has_comment ? ui_colors.text : ui_colors.text_dim;

    if (UI_TIGHT_TOUCH && r.h < 2 * ui_metrics.text)
        ui_text(r, texts.caption, color, UI_LEFT);  /* one line: ends in dots */
    else
        ui_text_wrapped(r, texts.caption, color, UI_LEFT);
}

static void game_draw(void)
{
    struct layout layout = make_layout();

    make_texts();
    if (ui_is_read())
        name_position();
    draw_names(layout.names);
    records_app->draw_board(layout.board);
    draw_moves(layout.moves, texts.has_comment
               && ui_text_wrapped_height(layout.caption.w, texts.caption)
                  > layout.caption.h + ui_metrics.text / 8);
    if (texts.has_comment)
        ui_target(rect_union(layout.moves, layout.caption), ID_TEXT);
    if (caption_lines() > 0)
        draw_caption(layout.caption);
    draw_buttons(layout.buttons);
}

/* ---- The menu ---- */

static void write_details(void)
{
    struct text_writer writer;

    text_writer_start(&writer, records_page, sizeof(records_page));
    records_app->write_details(&writer);
}

static void show_details(void)
{
    records_show_page(RECORDS_DETAILS, write_details);
}

static void show_comment(void)
{
    if (records_app->read_comment(position, records_page,
                                  sizeof(records_page)))
        records_show_page(LANG_ID3_COMMENT, NULL);
}

static void choose(void)
{
    records_app->choose(position);
}

static void next_game(void)
{
    records_game_open(number + 1);
    records_list_select(number);
    ui_replace(&records_game_screen);
}

#define OWN_ENTRIES     5

struct menu
{
    const char *names[OWN_ENTRIES + RECORDS_ENTRIES_MAX];
    void (*runs[OWN_ENTRIES + RECORDS_ENTRIES_MAX])(void);
    int count;
};

static void add_entry(struct menu *menu, int name, void (*run)(void))
{
    menu->names[menu->count] = ui_tr(name);
    menu->runs[menu->count++] = run;
}

static void open_menu(void)
{
    const char *label = has_choices ? records_app->choice(position) : "";
    int games = records_app->index->count, choice;
    struct menu menu = { .count = 0 };

    if (label && label[0])
        add_entry(&menu, RECORDS_VARIATIONS, choose);
    if (texts.has_comment)
        add_entry(&menu, RECORDS_READ_COMMENT, show_comment);
    for (int i = 0; i < records_app->entry_count; i++)
        add_entry(&menu, records_app->entries[i].name,
                  records_app->entries[i].run);
    add_entry(&menu, RECORDS_DETAILS, show_details);
    if (number + 1 < games)
        add_entry(&menu, RECORDS_NEXT_GAME, next_game);
    if (games > 1)
        add_entry(&menu, RECORDS_ALL_GAMES, ui_pop);
    choice = records_menu(menu.names, menu.count);
    if (choice >= 0)
        menu.runs[choice]();
    if (ui_current() == &records_game_screen)
        records_app->name_colors();     /* the appearance may have changed */
    ui_redraw();
}

/* ---- Events ---- */

/* A board that is shown in part is larger than its place on the screen */
static bool on_board(int x, int y)
{
    return rect_contains(make_layout().board, x, y);
}

static bool on_right(const struct ui_event *event)
{
    return event->x >= rect_mid_x(make_layout().board);
}

static void activate(const struct ui_event *event)
{
    switch (event->target)
    {
    case ID_BOARD:
        if (on_board(event->x, event->y))
            go_to(position + (on_right(event) ? 1 : -1));
        break;
    case ID_TEXT:
        show_comment();
        break;
    case ID_START:
        go_to(0);
        break;
    case ID_PREVIOUS:
        go_to(position - 1);
        break;
    case ID_CHOICE:
        choose();
        ui_redraw();
        break;
    case ID_NEXT:
        go_to(position + 1);
        break;
    case ID_END:
        go_to_end();
        break;
    }
}

static void hold(const struct ui_event *event)
{
    if (event->target == ID_NEXT || (event->target == ID_BOARD
                                     && on_right(event)))
        run(1);
    else if (event->target == ID_PREVIOUS || event->target == ID_BOARD)
        run(-1);
}

/* As a page is turned: the next one comes from the right */
static void swipe(const struct ui_event *event)
{
    if (running)
        run(0);
    else if (on_board(event->start_x, event->start_y))
        go_to(position + ui_swipe(event));
}

/* Left at the start goes back, as it does where nothing is further left */
static void key_left(const struct ui_event *event)
{
    if (position > 0)
        go_to(position - 1);
    else if (event->repeat == 0)
        ui_pop();
}

static bool handle(const struct ui_event *event)
{
    switch (event->type)
    {
    case UI_KEY_MENU:
    case UI_KEY_SELECT:
        open_menu();
        return true;
    case UI_KEY_RIGHT:
        go_to(position + 1);
        return true;
    case UI_KEY_LEFT:
        key_left(event);
        return true;
    case UI_KEY_UP:
        go_to(0);
        return true;
    case UI_KEY_DOWN:
        go_to_end();
        return true;
    case UI_ACTIVATE:
        activate(event);
        return true;
    case UI_ACTIVATE_LONG:
        hold(event);
        return true;
    case UI_TOUCH_UP:
        swipe(event);
        return true;
    default:
        return false;
    }
}

/* An event that changes nothing draws nothing */
static bool game_event(const struct ui_event *event)
{
    if (handle(event))
        ui_redraw_rect((struct rect) { 0, 0, 0, 0 });
    else
        return false;
    return true;
}

const struct ui_screen records_game_screen = {
    .name = "game", .enter = game_enter, .draw = game_draw,
    .event = game_event, .tick = game_tick, .tick_hz = RECORDS_WORK_HZ,
};
