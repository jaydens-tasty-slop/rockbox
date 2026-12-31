/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A board for games of two (chess, checkers, go) on lib/ui: its squares or
 * lines, a cursor for keys, the place chosen by Select or a tap, and marks for
 * the piece picked up, where it may go and the last move. The game draws its
 * own pieces.
 *
 * A place is column + row * columns. Row 0 is the first player's side and
 * column 0 that player's left; `turned` shows the board from the other side.
 * The screen using it sets `.grid` (Left held goes back) and gives the board
 * its events first.
 */
#ifndef MP_BOARD_H
#define MP_BOARD_H

#include "lib/ui/ui.h"

enum mp_board_style
{
    MP_BOARD_SQUARES,           /* chequered, pieces in the squares */
    MP_BOARD_LINES,             /* stones on the crossings */
    MP_BOARD_PLAIN,             /* equal squares on the theme's surface */
};

/* A place's marks, any together */
enum
{
    MP_MARK_PICKED = 1,         /* the piece being moved */
    MP_MARK_TARGET = 2,         /* where it may go */
    MP_MARK_LAST   = 4,         /* the last move */
    MP_MARK_ALERT  = 8,         /* a king in check */
};

struct mp_board
{
    enum mp_board_style style;
    int columns, rows;
    int id;                     /* its ui_target() id */
    bool turned;
    /* The piece at `place`, if any, in r (a square, or the box around a
     * crossing) */
    void (*draw_piece)(struct rect r, int place);
    int (*marks)(int place);    /* optional */

    /* the board's own */
    int cursor;
    struct rect shown;          /* where it was last drawn */
    int cell;                   /* px from one place to the next */
};

/* The largest board that fits in `area`, in its middle */
void mp_board_draw(struct mp_board *board, struct rect area);

/* For the screen's event(): returns true if the board used the event, and
 * sets *chosen to the place Select or a tap chose (the cursor is there
 * now), else to -1 */
bool mp_board_event(struct mp_board *board, const struct ui_event *event,
                    int *chosen);

void mp_board_set_cursor(struct mp_board *board, int place);
struct rect mp_board_place_rect(const struct mp_board *board, int place);
/* For speech, after mp_board_draw() and only when ui_is_read(): the place the
 * cursor is on, with the piece there in a word or two, or "" */
void mp_board_say_cursor(const struct mp_board *board, const char *piece);
/* "E4": columns are letters and rows numbers, as in chess */
void mp_board_place_name(const struct mp_board *board, int place, char name[8]);
void mp_board_redraw_place(const struct mp_board *board, int place);

/* Colours for pieces that read on the board in light and dark themes */
ui_color mp_board_dark_piece(void);
ui_color mp_board_light_piece(void);

#endif /* MP_BOARD_H */
