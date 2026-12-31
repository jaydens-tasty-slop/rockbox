/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where the puzzle is on the screen. The games draw at any size, so a
 * magnified puzzle is drawn large with only a part of it in view; nothing is
 * kept in memory for it. */
#include "touch.h"

/* The smallest square a finger hits without trouble, and the size to magnify
 * to; games with GAME_SMALL_PARTS need them larger by half. On the glass
 * they are 3.3 and 5.6 mm. */
#define TINY_SQUARE   (LCD_DPI * 33 / 254)
#define LARGE_SQUARE  (LCD_DPI * 56 / 254)

struct board board;

static int for_a_finger(int square)
{
    return game_input()->flags & GAME_SMALL_PARTS ? square * 3 / 2 : square;
}

/* The space around the squares that nothing is drawn in */
static int empty_edge(void)
{
    return board.square * game_input()->margin / 100;
}

/* The largest size at which the puzzle is within w x h */
static void set_size(int w, int h)
{
    midend_size(puzzle, &w, &h, true, 1.0);
    board.puzzle.w = w;
    board.puzzle.h = h;
    board.square = midend_tilesize(puzzle);
}

/* Along one side: in the middle if all of it can be seen, else without a gap
 * at either end */
static int place(int start, int area_start, int area_size, int size, int edge)
{
    if (size - 2 * edge <= area_size)
        return area_start + (area_size - size) / 2;
    return ui_clamp(start, area_start + area_size - size + edge,
                    area_start - edge);
}

static void keep_in_place(void)
{
    struct rect *r = &board.puzzle;
    int edge = empty_edge();

    r->x = place(r->x, board.area.x, board.area.w, r->w, edge);
    r->y = place(r->y, board.area.y, board.area.h, r->h, edge);
}

/* The empty edge may be outside the area, which leaves more for the squares.
 * It grows with them, so go up in small steps while it fits. */
static void fit(void)
{
    int w = board.area.w, h = board.area.h;

    set_size(w, h);
    for (int extra = 2; extra <= board.area.w / 4; extra += 2) {
        struct board before = board;

        set_size(w + extra, h + extra);
        if (board.puzzle.w - 2 * empty_edge() > w ||
            board.puzzle.h - 2 * empty_edge() > h) {
            board = before;
            break;
        }
    }
    /* the games keep the size of the last call */
    set_size(board.puzzle.w, board.puzzle.h);
}

void board_layout(struct rect area)
{
    board.area = area;
    board.magnified = false;
    if (!have_puzzle)
        return;
    fit();
    keep_in_place();
}

void board_show_all(void)
{
    board_layout(board.area);
}

void board_magnify(int x, int y)
{
    int wanted = MAX(for_a_finger(LARGE_SQUARE), board.square * 3 / 2);
    int from_left = x - board.puzzle.x, from_top = y - board.puzzle.y;
    int w = board.puzzle.w, h = board.puzzle.h, square = board.square;

    set_size(w * wanted / square + wanted / 2,
             h * wanted / square + wanted / 2);
    board.puzzle.x = rect_mid_x(board.area) - from_left * board.puzzle.w / w;
    board.puzzle.y = rect_mid_y(board.area) - from_top * board.puzzle.h / h;
    board.magnified = true;
    keep_in_place();
}

bool board_move(int dx, int dy)
{
    struct rect before = board.puzzle;

    board.puzzle = rect_offset(board.puzzle, dx, dy);
    keep_in_place();
    return board.puzzle.x != before.x || board.puzzle.y != before.y;
}

bool board_is_tiny(void)
{
    return !board.magnified && !(game_input()->flags & GAME_COARSE) &&
           board.square < for_a_finger(TINY_SQUARE);
}
