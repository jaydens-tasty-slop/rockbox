/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The games of a PGN file: where each begins, who played, and one game's
 * moves. Plain C, tested natively. Long work is done in steps, for a caller
 * that has a screen to draw. */
#ifndef PGN_H
#define PGN_H

#include "../bluetooth/chess/chess_model.h"
#include "pgn_text.h"

#define PGN_PLIES_MAX   1200    /* the longest serious games have 540 */
#define PGN_NAME_SIZE   64

/* Which of the tokens belong to one game */
struct pgn_walker
{
    enum { PGN_BETWEEN, PGN_IN_TAGS, PGN_IN_MOVES } place;
    bool has_event;
    int depth;                  /* of variations */
};

/* ---- The index ---- */

struct pgn_index
{
    struct text_index list;
    /* its own */
    struct pgn_lexer lexer;
    struct pgn_walker walker;
};

void pgn_index_start(struct pgn_index *index, struct text_file *text,
                     uint32_t *starts, int room);
/* Reads on for `tokens` tokens */
void pgn_index_step(struct pgn_index *index, int tokens);

/* ---- A game's tags ---- */

/* Empty where the file has no tag, or only a ? */
struct pgn_tags
{
    char white[PGN_NAME_SIZE], black[PGN_NAME_SIZE];
    char event[PGN_NAME_SIZE], site[PGN_NAME_SIZE], opening[PGN_NAME_SIZE];
    char date[16];              /* 1858.??.?? becomes 1858 */
    char round[12], white_elo[8], black_elo[8];
    enum pgn_result result;
};

/* For a row of a list: reads no further than the tags */
void pgn_read_tags(struct text_file *text, uint32_t start,
                   struct pgn_tags *tags);

/* ---- A game ---- */

enum pgn_problem { PGN_NO_PROBLEM, PGN_BAD_MOVE, PGN_BAD_POSITION,
                   PGN_TOO_LONG, PGN_READ_ERROR };

struct pgn_game
{
    struct pgn_tags tags;
    struct chess start;
    int first_number;           /* of the first move: 1, or from the FEN */
    int plies;
    chess_move moves[PGN_PLIES_MAX];
    uint8_t marks[PGN_PLIES_MAX];           /* 1 to 6: ! ? !! ?? !? ?! */
    /* The comment behind ply n, at n + 1; 0 has the one before the first
     * move. Where it is in the file, 0 for none. */
    uint32_t comments[PGN_PLIES_MAX + 1];
    bool has_comments;
    enum pgn_problem problem;   /* the moves end there */
    char problem_word[PGN_WORD_SIZE];
    bool is_done;
    /* its own */
    struct pgn_lexer lexer;
    struct pgn_walker walker;
    struct chess now;
    struct text_writer comment_test;
    uint32_t tested_comment;
};

void pgn_game_start(struct pgn_game *game, struct text_file *text,
                    uint32_t start);
/* Reads on for one token; most of the work is in one that is a move */
void pgn_game_step(struct pgn_game *game);

/* The comments behind the first `ply` moves' last one; false if there are
 * none */
bool pgn_comment(struct pgn_game *game, int ply, char *out, int size);

/* The position after `ply` moves */
void pgn_position(const struct pgn_game *game, int ply, struct chess *chess);
/* The number of the move that is made at `ply` (the first is 0), and whose */
int pgn_move_number(const struct pgn_game *game, int ply);
int pgn_side(const struct pgn_game *game, int ply);

/* Forsyth-Edwards Notation. False, and the usual start, if it is wrong. */
bool pgn_read_fen(const char *fen, struct chess *chess, int *first_number);

/* "!", "?!" and so on, for a mark of 1 to 6; else "" */
const char *pgn_mark_text(int mark);

#endif /* PGN_H */
