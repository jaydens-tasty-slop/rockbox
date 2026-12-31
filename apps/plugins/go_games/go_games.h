/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game of an SGF file for the viewer (game.c) and its board (board.c).
 * Positions are nodes of the file; the first one, 0, is shown at the start. */
#ifndef GO_GAMES_H
#define GO_GAMES_H

#define TEXTS_FOR_go_games
#include "../game_records/records.h"
#include "sgf.h"

/* ---- game.c ---- */

void game_start(uint32_t start);
void game_step(void);
bool game_is_read(void);
int game_last_node(void);
void game_set_node(int target);
void game_write_texts(int node, struct records_texts *texts);
bool game_read_comment(int node, char *out, int size);
bool game_has_long_texts(void);
void game_write_details(struct text_writer *writer);
void game_read_name(int side, char *name, int size);
int game_taken(int side);
const char *game_choice(int node);
void game_choose(int node);

/* ---- board.c ---- */

extern struct mp_board board_view;
extern struct go_board board;
extern struct sgf_marks board_marks;

/* After the stones or marks have changed */
void board_changed(void);
int board_look(int point);
void board_draw(struct rect r);
void board_name_colors(void);
/* Closer, or all of it again. A text for the menu. */
void board_zoom(void);
ui_text_id board_zoom_text(void);

#endif /* GO_GAMES_H */
