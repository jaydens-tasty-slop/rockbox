/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The front end for players worked by touch: between its own files.
 *
 *   main.c          starting, saved games, what the games call for
 *   games.c         how each game is played by touch, as a table
 *   game_texts.c    a game's texts; those in lang/ are for this front end
 *   game_words.c    what the games say, in the player's language
 *   board.c         where the puzzle is on the screen, and magnifying it
 *   drawing.c       the games' drawing, on the plugin UI library
 *   surface.c       the framebuffer they draw on
 *   lettering.c     text at any size
 *   icon_bar.c      the row of buttons
 *   palette.c       the games' colours, by day and by night
 *   finger.c        a finger on the puzzle as the mouse the games know
 *   memory.c        the heap, and running out of it
 *   stack.c         the stack the puzzles run on, and which are too large
 *   speech.c        lists and results aloud, for the front end with keys
 *   screen_board.c  the screen: the puzzle, its buttons, the number keys
 *   game_menu.c     the menu, the kinds of puzzle, settings, help
 *
 * Players with keys only have ../rockbox.c instead. */
#ifndef PUZZLES_TOUCH_H
#define PUZZLES_TOUCH_H

#include "lettering.h"
#include "lib/ui/ui.h"
#include "plugintexts/puzzles.h"
#include "src/puzzles.h"

/* ---- how a game is played (games.c) ---- */

enum game_flags {
    /* A finger that moves draws or carries something; in other games it
     * moves a magnified puzzle */
    GAME_DRAGS = 1 << 0,
    /* ... with the second mouse button */
    GAME_DRAGS_SECOND = 1 << 1,
    /* What is tapped is an edge between squares, or smaller than one */
    GAME_SMALL_PARTS = 1 << 2,
    /* A tap need not hit anything small: never magnify for it */
    GAME_COARSE = 1 << 3,
    GAME_HAS_HINT = 1 << 4,
    /* Numbers have pencil marks */
    GAME_PENCIL = 1 << 5,
    /* Black and white mean something */
    GAME_FIXED_COLORS = 1 << 6,
    /* The hues are the puzzle, not the greys around them */
    GAME_FIXED_HUES = 1 << 7,
    /* Raised tiles: shades darker than the window's are shadow */
    GAME_RAISED = 1 << 8,
};

struct game_input {
    const char *name;           /* the game's own */
    unsigned flags;
    const struct picture *second;   /* for what the second button does, with
                                     * a finger that is held; NULL: nothing */
    int margin;                 /* empty edge around the puzzle, in
                                 * hundredths of a square */
    unsigned char background;   /* which of its colours is around it */
    unsigned char pale_ink;     /* one that is ink though as pale as a tint:
                                 * the colour before it, dimmed. 0: none */
};

const struct game_input *game_input(void);

/* ---- texts ---- */

extern const struct ui_text_table puzzles_texts;    /* the game's own too */

#define GAME_TEXT_SIZE 128

/* The games name their kinds and settings, and say what is wrong, in English:
 * the same with the words that lang/ has translated */
void translate_game_text(char text[GAME_TEXT_SIZE], const char *english);

/* ---- the game being played (main.c) ---- */

extern midend *puzzle;
extern bool have_puzzle;        /* false: none made or loaded yet */

/* One of the kind that is set. false: memory ran out, and what was saved is
 * back. */
bool new_puzzle(void);
void save_puzzle(void);
/* Have the game do something that allocates. false: memory ran out, or it took
 * long and Back stopped it, and the puzzle is back as it was before, or gone
 * (have_puzzle). */
bool play(void (*step)(void));
/* The same with a message, until Back stops it: then the puzzle is as before */
void play_long(const char *what, void (*step)(void));

/* ---- where the puzzle is (board.c) ---- */

struct board {
    struct rect area;           /* the part of the screen it has */
    struct rect puzzle;         /* the whole of it; larger than the area when
                                 * magnified */
    int square;                 /* the game's unit, usually a square's side */
    bool magnified;
};
extern struct board board;

/* Fit the puzzle in the area again: its size or the area has changed */
void board_layout(struct rect area);
/* Magnify it with this point of the screen in the middle */
void board_magnify(int x, int y);
void board_show_all(void);
/* Move a magnified puzzle; false: it can't go further */
bool board_move(int dx, int dy);
/* Too small to be hit by a finger as it is */
bool board_is_tiny(void);

/* ---- drawing (drawing.c, palette.c, lettering.c) ---- */

extern const drawing_api screen_drawing;
extern char status_text[80];

/* All of it, in the screen's draw() */
void draw_puzzle(void);

/* The games have drawn since it was last asked */
bool drawing_happened(void);
bool is_drawing(void);

extern ui_color *palette;
void palette_load(void);

/* ---- a finger on the puzzle (finger.c) ---- */

/* Taps do what a held finger does, and the other way round */
extern bool second_first;

/* true: the finger is on the puzzle, or was when it landed */
bool finger_event(const struct ui_event *event);
void finger_tick(void);
bool finger_wants_ticks(void);
/* The puzzle was drawn anew with something being carried on it */
void finger_puzzle_redrawn(void);
/* Do at the last tapped place what a tap does now */
void finger_tap_again(void);
void finger_forget(void);

/* ---- the screen (screen_board.c) ---- */

extern const struct ui_screen board_screen;

void send_to_game(int x, int y, int button);
/* The puzzle or the look is another: lay the screen out for it */
void board_screen_changed(void);
/* Shown instead of it during long work; NULL: that is over */
void board_screen_busy(const char *what);
bool board_screen_stop_asked(void);
/* The games' own animation runs */
void set_game_clock(bool running);
void redraw_status(void);

/* ---- the menu (game_menu.c) ---- */

/* `leaving`: Back in the menu leaves the app rather than closing the menu */
void game_menu(bool leaving);

#endif
