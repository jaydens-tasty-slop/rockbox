/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game of Sudoku: the board, what may be done to it, and its file.
 *
 *   game.c          the board, undoing, conflicts
 *   file.c          .ss files, and any other text with a line a row
 *   screen_board.c  the screen, by touch and with keys
 *   main.c          starting, the menu, settings
 *
 * ../generator.c makes and solves puzzles; its struct is the game's. */
#ifndef SUDOKU_GAME_H
#define SUDOKU_GAME_H

#include "plugin.h"
#include "../sudoku.h"

#define SIDE  9
#define CELLS (SIDE * SIDE)

extern struct sudoku_state_t game;

/* Cells are 0..80, row by row; numbers 0 (none) to 9; bit n of the marks is
 * the pencil mark n */
int  game_number(int cell);
int  game_marks(int cell);
bool game_is_given(int cell);           /* part of the puzzle */
bool game_is_in_conflict(int cell);     /* the same number in its row,
                                         * column or box */
bool game_cells_meet(int a, int b);     /* share a row, column or box */
int  game_count_of(int number);         /* how many are on the board */
bool game_is_solved(void);
bool game_givens_conflict(void);        /* the puzzle itself is wrong */

/* Moves, which can be undone. Given cells stay, except in a puzzle that is
 * being entered. */
void game_enter(int cell, int number, bool tidy_marks); /* the number that is
                                         * there already: erases it */
void game_toggle_mark(int cell, int number);
void game_erase(int cell);
void game_fill_marks(void);             /* all that are possible */
bool game_solve(void);
void game_start_again(void);

bool game_can_undo(void);
bool game_can_redo(void);
int  game_undo(void);                   /* returns the cell */
int  game_redo(void);

/* A board of its own: empty, or the built-in puzzle */
void game_clear(void);
void game_load_default(void);
void game_forget_moves(void);           /* the board came from elsewhere */

/* The copy that "Back to saved" returns to */
void game_keep_copy(void);
void game_restore_copy(void);

/* file.c */
bool game_load(const char *path);
/* game_load() failed because of the card. game_save() leaves that file. */
bool game_is_unread(const char *path);
/* false: it may not be saved */
bool game_save(const char *path);

#endif
