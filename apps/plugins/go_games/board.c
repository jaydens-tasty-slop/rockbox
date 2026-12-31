/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The board: stones, and the marks and letters the file puts on points. Seen
 * closer, a part of it shows that follows the moves. */
#include "go_games.h"

#define CLOSE_POINTS    11      /* across, seen closer */
#define EDGE_MIN        8       /* px a point; smaller stones are all colour */
#define LETTER_WIDTH    6       /* of FONT_SYSFIXED, the smallest there is */
#define LETTER_HEIGHT   8

static void draw_point(struct rect r, int point);
static int point_marks(int point);

struct mp_board board_view = {
    .style = MP_BOARD_LINES, .id = RECORDS_BOARD_ID,
    .draw_piece = draw_point, .marks = point_marks,
    .cursor = -1,               /* nothing is chosen on it */
};
struct go_board board;
struct sgf_marks board_marks;

static bool is_close;
static int middle;              /* the point in the middle then */

/* ---- What shows ---- */

/* The last move has a mark of its own, but not under one of the file's */
static int point_marks(int point)
{
    return point == board.last && !board_marks.mark[point] ? MP_MARK_LAST : 0;
}

int board_look(int point)
{
    const char *label = board_marks.label[point];
    int mark = board_marks.mark[point], look;

    look = board.point[point] | mark << 2 | point_marks(point) << 4;
    if (mark == SGF_LABEL)
        for (int i = 0; label[i]; i++)
            look = look * 31 + label[i];
    return look & 0xFFFF;
}

/* Where to look: at the last move, else at what is marked */
static int find_middle(void)
{
    if (board.last >= 0)
        return board.last;
    for (int i = 0; board_marks.has_any && i < board.columns * board.rows; i++)
        if (board_marks.mark[i])
            return i;
    return middle;
}

void board_changed(void)
{
    int old_middle = middle;

    middle = find_middle();
    if (is_close && middle != old_middle)
        ui_redraw_rect((struct rect) { 0, 0, LCD_WIDTH, LCD_HEIGHT });
}

void board_zoom(void)
{
    is_close = !is_close;
}

ui_text_id board_zoom_text(void)
{
    return is_close ? GO_WHOLE_BOARD : GO_ZOOM_IN;
}

/* ---- Colours ---- */

static ui_color stone_color(enum go_stone stone)
{
    return stone == GO_BLACK_STONE ? mp_board_dark_piece()
                                   : mp_board_light_piece();
}

static ui_color stone_edge(enum go_stone stone)
{
    return ui_mix(stone_color(stone), stone == GO_BLACK_STONE
                  ? 0xFFFFFF : 0x000000, 35);
}

/* On stones and on wood */
static ui_color mark_color(enum go_stone under)
{
    return under == GO_BLACK_STONE ? mp_board_light_piece()
                                   : mp_board_dark_piece();
}

void board_name_colors(void)
{
    const ui_color colors[] = {
        records_wood(false), stone_color(GO_BLACK_STONE),
        stone_color(GO_WHITE_STONE), ui_mix(records_wood(false), 0x000000, 65),
        stone_edge(GO_WHITE_STONE), stone_edge(GO_BLACK_STONE),
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

/* ---- Marks ---- */

static void draw_triangle(int x, int y, int size, int thickness,
                          ui_color color)
{
    int low = y + size * 2 / 3;

    ui_line(x, y - size, x + size, low, thickness, color);
    ui_line(x + size, low, x - size, low, thickness, color);
    ui_line(x - size, low, x, y - size, thickness, color);
}

static void draw_cross(int x, int y, int size, int thickness, ui_color color)
{
    ui_line(x - size, y - size, x + size, y + size, thickness, color);
    ui_line(x - size, y + size, x + size, y - size, thickness, color);
}

static void draw_box(int x, int y, int size, bool filled, int thickness,
                     ui_color color)
{
    struct rect box = { x - size, y - size, 2 * size + 1, 2 * size + 1 };

    if (filled)
        ui_fill(box, color);
    else
        ui_outline_round(box, 0, thickness, color);
}

/* False: it doesn't fit, or is empty */
static bool draw_label(struct rect r, const char *label, ui_color color)
{
    int width = LETTER_WIDTH * rb->utf8length(label);

    if (width == 0 || width > r.w + 1 || r.h < LETTER_HEIGHT)
        return false;
    ui_text_run(r.x + (r.w - width + 1) / 2, r.y + (r.h - LETTER_HEIGHT + 1) / 2,
                label, FONT_SYSFIXED, false, color);
    return true;
}

static void draw_mark(struct rect r, int point)
{
    enum sgf_mark mark = board_marks.mark[point];
    enum go_stone stone = board.point[point];
    ui_color color = mark_color(stone);
    int x = rect_mid_x(r), y = rect_mid_y(r), size = MAX(1, r.w / 4);
    int thickness = MAX(1, r.w / 12);

    /* the lines would run through it */
    if (stone == GO_NONE && mark < SGF_BLACK_AREA)
        ui_fill(rect_inset(r, r.w / 8, r.h / 8), records_wood(false));
    else if (stone == GO_NONE && mark == SGF_LABEL)
        ui_fill(r, records_wood(false));
    switch (mark)
    {
    case SGF_CIRCLE:
        ui_ring(x, y, size + 1, thickness, color);
        break;
    case SGF_SQUARE:
        draw_box(x, y, size, false, thickness, color);
        break;
    case SGF_TRIANGLE:
        draw_triangle(x, y, size + 1, thickness, color);
        break;
    case SGF_CROSS:
        draw_cross(x, y, size, thickness, color);
        break;
    case SGF_SELECTED:
        draw_box(x, y, size, true, thickness, color);
        break;
    case SGF_BLACK_AREA:
        draw_box(x, y, MAX(1, r.w / 6), true, 1, stone_color(GO_BLACK_STONE));
        break;
    case SGF_WHITE_AREA:
        draw_box(x, y, MAX(1, r.w / 6), true, 1, stone_color(GO_WHITE_STONE));
        break;
    case SGF_LABEL:
        if (!draw_label(r, board_marks.label[point], color))
            draw_box(x, y, 1, true, 1, color);
        break;
    default:
        break;
    }
}

/* ---- The board ---- */

static void draw_point(struct rect r, int point)
{
    enum go_stone stone = board.point[point];
    int radius = MAX(2, r.w * 47 / 100), x = rect_mid_x(r), y = rect_mid_y(r);
    int edge = r.w < EDGE_MIN ? 0 : 1;

    if (stone != GO_NONE)
    {
        if (edge)
            ui_circle(x, y, radius, stone_edge(stone));
        ui_circle(x, y, radius - edge, stone_color(stone));
    }
    if (board_marks.mark[point])
        draw_mark(r, point);
}

/* How far a side of the board is moved so that `at` of `count` is in the
 * middle of `room` px, but nothing beyond the edge shows */
static int offset_of(int at, int count, int cell, int room)
{
    int offset = room / 2 - at * cell - cell / 2;

    if (count * cell <= room)
        return (room - count * cell) / 2;
    return ui_clamp(offset, room - count * cell, 0);
}

void board_draw(struct rect r)
{
    int cell = MIN(r.w, r.h) / CLOSE_POINTS;
    int column = middle % board.columns, row = middle / board.columns;
    struct rect whole = { r.x, r.y, board.columns * cell, board.rows * cell };
    struct rect previous;

    if (!is_close || cell <= MIN(r.w / board.columns, r.h / board.rows))
    {
        mp_board_draw(&board_view, r);
        return;
    }
    whole.x += offset_of(column, board.columns, cell, r.w);
    whole.y += offset_of(board.rows - 1 - row, board.rows, cell, r.h);
    previous = ui_clip(r);
    mp_board_draw(&board_view, whole);
    ui_clip_restore(previous);
}
