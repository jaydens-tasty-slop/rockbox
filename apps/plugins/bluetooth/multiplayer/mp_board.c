/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A board for games of two (mp_board.h) */
#include "plugin.h"
#include "mp_board.h"

/* The board's own colours, toned down in a dark theme */
#define WOOD_LIGHT      0xE4CBA0
#define WOOD_DARK       0x9A6A44
#define DARK_PIECE      0x2A2522
#define LIGHT_PIECE     0xF6F2EA
#define DARK_THEME_DIM  35          /* percent towards the background */

static int luminance(ui_color color)
{
    return ((color >> 16 & 0xFF) * 3 + (color >> 8 & 0xFF) * 6
            + (color & 0xFF)) / 10;
}

static ui_color toned(ui_color color)
{
    if (luminance(ui_colors.background) >= 128)
        return color;
    return ui_mix(color, ui_colors.background, DARK_THEME_DIM);
}

ui_color mp_board_dark_piece(void)
{
    return DARK_PIECE;
}

/* The pieces keep their contrast in a dark theme; only the board is dimmed */
ui_color mp_board_light_piece(void)
{
    return LIGHT_PIECE;
}

/* ---- Places and the screen ---- */

/* Where a place shows: column from the left, row from the top */
static void on_screen(const struct mp_board *board, int place, int *x, int *y)
{
    int column = place % board->columns, row = place / board->columns;

    *x = board->turned ? board->columns - 1 - column : column;
    *y = board->turned ? row : board->rows - 1 - row;
}

static int from_screen(const struct mp_board *board, int x, int y)
{
    int column = board->turned ? board->columns - 1 - x : x;
    int row = board->turned ? y : board->rows - 1 - y;

    return column + row * board->columns;
}

struct rect mp_board_place_rect(const struct mp_board *board, int place)
{
    int x, y;

    on_screen(board, place, &x, &y);
    return (struct rect) { board->shown.x + x * board->cell,
                           board->shown.y + y * board->cell,
                           board->cell, board->cell };
}

void mp_board_redraw_place(const struct mp_board *board, int place)
{
    ui_redraw_rect(mp_board_place_rect(board, place));
}

void mp_board_set_cursor(struct mp_board *board, int place)
{
    mp_board_redraw_place(board, board->cursor);
    board->cursor = place;
    mp_board_redraw_place(board, place);
}

/* ---- Drawing ---- */

/* The points marked on a go board: corners and middle, 19 has the sides */
static bool is_star_point(const struct mp_board *board, int place)
{
    int size = board->columns, edge = size >= 13 ? 3 : 2, middle = size / 2;
    int column = place % size, row = place / size;
    bool on_column = column == edge || column == size - 1 - edge
                     || column == middle;
    bool on_row = row == edge || row == size - 1 - edge || row == middle;

    if (size != board->rows || size < 9 || size % 2 == 0 || !on_column
        || !on_row)
        return false;
    return size >= 19 || (column == middle) == (row == middle);
}

static void draw_crossing(const struct mp_board *board, int place,
                          struct rect r)
{
    ui_color line = ui_mix(toned(WOOD_LIGHT), 0x000000, 65);
    int x, y, middle_x = rect_mid_x(r), middle_y = rect_mid_y(r);
    int left = r.x, right = rect_right(r), top = r.y, bottom = rect_bottom(r);

    on_screen(board, place, &x, &y);
    if (x == 0)
        left = middle_x;
    if (x == board->columns - 1)
        right = middle_x + 1;
    if (y == 0)
        top = middle_y;
    if (y == board->rows - 1)
        bottom = middle_y + 1;
    ui_fill(r, toned(WOOD_LIGHT));
    ui_fill((struct rect) { left, middle_y, right - left, 1 }, line);
    ui_fill((struct rect) { middle_x, top, 1, bottom - top }, line);
    if (is_star_point(board, place))
        ui_circle(middle_x, middle_y, MAX(1, board->cell / 7), line);
}

/* A plain board's lines: each square has its left and top one, the last
 * column and row the far ones too */
static void draw_grid_lines(const struct mp_board *board, int place,
                            struct rect r)
{
    int x, y;

    on_screen(board, place, &x, &y);
    ui_fill((struct rect) { r.x, r.y, 1, r.h }, ui_colors.outline);
    ui_fill((struct rect) { r.x, r.y, r.w, 1 }, ui_colors.outline);
    if (x == board->columns - 1)
        ui_fill((struct rect) { rect_right(r) - 1, r.y, 1, r.h },
                ui_colors.outline);
    if (y == board->rows - 1)
        ui_fill((struct rect) { r.x, rect_bottom(r) - 1, r.w, 1 },
                ui_colors.outline);
}

static void draw_square(const struct mp_board *board, int place, int marks,
                        struct rect r)
{
    int column = place % board->columns, row = place / board->columns;
    ui_color ground = board->style == MP_BOARD_PLAIN ? ui_colors.surface
        : toned((column + row) % 2 == 0 ? WOOD_DARK : WOOD_LIGHT);

    if (marks & MP_MARK_ALERT)
        ground = ui_mix(ground, ui_colors.negative, 55);
    else if (marks & MP_MARK_PICKED)
        ground = ui_mix(ground, ui_colors.accent, 55);
    else if (marks & MP_MARK_LAST)
        ground = ui_mix(ground, ui_colors.accent, 30);
    ui_fill(r, ground);
    if (board->style == MP_BOARD_PLAIN)
        draw_grid_lines(board, place, r);
}

/* What lies over the piece: where it may go, the last stone, the cursor */
static void draw_over(const struct mp_board *board, int place, int marks,
                      struct rect r)
{
    int thickness = MAX(1, board->cell / 12);

    if (marks & MP_MARK_TARGET)
        ui_circle(rect_mid_x(r), rect_mid_y(r), MAX(2, board->cell / 6),
                  ui_colors.accent);
    if (board->style == MP_BOARD_LINES && (marks & MP_MARK_LAST))
        ui_ring(rect_mid_x(r), rect_mid_y(r), MAX(2, board->cell / 4),
                thickness, ui_colors.accent);
    /* around a stone, a crossing's cursor is thin: the stone fills the box */
    if (place == board->cursor && ui_is_focused(board->id))
        ui_outline_round(r, MAX(1, board->cell / 6),
                         board->style == MP_BOARD_LINES ? thickness
                                                        : thickness + 1,
                         ui_colors.accent);
}

#if UI_SPEECH
void mp_board_place_name(const struct mp_board *board, int place, char name[8])
{
    rb->snprintf(name, 8, "%c%d", 'A' + place % board->columns,
                 place / board->columns + 1);
}

/* "E4, White, Pawn, On", which is the one picked up; "OK" is where that may
 * go */
void mp_board_say_cursor(const struct mp_board *board, const char *piece)
{
    int marks = board->marks ? board->marks(board->cursor) : 0;
    char place[8], text[56];

    mp_board_place_name(board, board->cursor, place);
    rb->snprintf(text, sizeof(text), "%s, %s%s", place, piece,
                 marks & MP_MARK_PICKED ? ", On"
                 : marks & MP_MARK_TARGET ? ", OK" : "");
    ui_name(board->id, text);
}
#endif

void mp_board_draw(struct mp_board *board, struct rect area)
{
    int places = board->columns * board->rows;
#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
    struct rect before = board->shown;
#endif

    board->cell = MIN(area.w / board->columns, area.h / board->rows);
    board->shown = rect_centered(area, board->cell * board->columns,
                                 board->cell * board->rows);
#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
    if (rb->memcmp(&before, &board->shown, sizeof(before)) != 0)
        ui_log("board: at %d,%d, squares of %d", board->shown.x,
               board->shown.y, board->cell);
#endif
    ui_target(board->shown, board->id);
    for (int place = 0; place < places; place++)
    {
        struct rect r = mp_board_place_rect(board, place);
        int marks;

        if (!ui_visible(r))
            continue;
        marks = board->marks ? board->marks(place) : 0;
        if (board->style == MP_BOARD_LINES)
            draw_crossing(board, place, r);
        else
            draw_square(board, place, marks, r);
        board->draw_piece(r, place);
        draw_over(board, place, marks, r);
    }
}

/* ---- Keys and touch ---- */

/* A step on the screen, around at the edges */
static void move_cursor(struct mp_board *board, int dx, int dy)
{
    int x, y;

    on_screen(board, board->cursor, &x, &y);
    x = (x + dx + board->columns) % board->columns;
    y = (y + dy + board->rows) % board->rows;
    mp_board_set_cursor(board, from_screen(board, x, y));
}

static int place_at(const struct mp_board *board, int x, int y)
{
    if (board->cell <= 0 || !rect_contains(board->shown, x, y))
        return -1;
    return from_screen(board, (x - board->shown.x) / board->cell,
                       (y - board->shown.y) / board->cell);
}

bool mp_board_event(struct mp_board *board, const struct ui_event *event,
                    int *chosen)
{
    *chosen = -1;
    switch (event->type)
    {
    case UI_KEY_UP:
        move_cursor(board, 0, -1);
        return true;
    case UI_KEY_DOWN:
        move_cursor(board, 0, 1);
        return true;
    case UI_KEY_LEFT:
        move_cursor(board, -1, 0);
        return true;
    case UI_KEY_RIGHT:
        move_cursor(board, 1, 0);
        return true;
    case UI_KEY_SELECT:
        *chosen = board->cursor;
        return true;
    case UI_ACTIVATE:           /* only a tap: the board took Select */
        if (event->target != board->id)
            return false;
        *chosen = place_at(board, event->x, event->y);
        if (*chosen >= 0)
            mp_board_set_cursor(board, *chosen);
        return true;
    default:
        return false;
    }
}
