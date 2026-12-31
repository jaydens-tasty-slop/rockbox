/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game of a PGN file for the viewer: game.c */
#ifndef CHESS_GAMES_H
#define CHESS_GAMES_H

#define TEXTS_FOR_chess_games
#include "../game_records/records.h"

extern struct mp_board game_board;

void game_start(uint32_t start);
void game_step(void);
bool game_is_read(void);
int game_plies(void);
void game_set_ply(int target);
void game_write_texts(int ply, struct records_texts *texts);
bool game_read_comment(int ply, char *out, int size);
bool game_has_long_texts(void);
void game_write_details(struct text_writer *writer);
void game_read_name(int side, char *name, int size);
int game_square_look(int square);
void game_draw_board(struct rect r);
void game_name_colors(void);

#endif /* CHESS_GAMES_H */
