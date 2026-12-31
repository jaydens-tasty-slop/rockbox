/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of chess. Plain C, no drawing, tested natively.
 *
 * A square is column + row * 8: a1 is 0, h1 7, a8 56. A move is its two
 * squares and, for a pawn reaching the last row, the piece it becomes.
 * The game ends by checkmate or stalemate, and is drawn by 50 moves each
 * without a capture or a pawn's move, by the same position a third time, or
 * when neither side has enough left to mate.
 */
#ifndef CHESS_MODEL_H
#define CHESS_MODEL_H

#include <stdbool.h>
#include <stdint.h>

#define CHESS_SQUARES   64
#define CHESS_MOVES_MAX 256     /* more than a position has (218) */
#define CHESS_SEEN_MAX  102     /* positions since the last capture or pawn move */

enum chess_kind { CHESS_NONE, CHESS_PAWN, CHESS_KNIGHT, CHESS_BISHOP,
                  CHESS_ROOK, CHESS_QUEEN, CHESS_KING };
#define CHESS_BLACK     8       /* a square's piece: kind | CHESS_BLACK */
#define CHESS_KIND(piece)   ((piece) & 7)
#define CHESS_SIDE(piece)   ((piece) >> 3 & 1)      /* 0 White, 1 Black */

enum { CHESS_WHITE_SHORT = 1, CHESS_WHITE_LONG = 2, CHESS_BLACK_SHORT = 4,
       CHESS_BLACK_LONG = 8 };

/* from | to << 6 | promotion's kind << 12 */
typedef uint16_t chess_move;
#define CHESS_MOVE(from, to, kind)  ((chess_move)((from) | (to) << 6 | (kind) << 12))
#define CHESS_FROM(move)        ((move) & 63)
#define CHESS_TO(move)          ((move) >> 6 & 63)
#define CHESS_PROMOTION(move)   ((move) >> 12 & 7)
#define CHESS_NO_MOVE           0       /* a1 to a1 */

struct chess_position
{
    uint8_t square[CHESS_SQUARES];
    uint8_t to_move;            /* 0 White, 1 Black */
    uint8_t castling;           /* the rights still kept */
    int8_t en_passant;          /* the square a pawn just passed over, or -1 */
    uint8_t quiet;              /* moves of both since a capture or pawn move */
};

struct chess
{
    struct chess_position now;
    uint32_t seen[CHESS_SEEN_MAX];  /* positions since, for repetitions */
    int seen_count;
};

enum chess_end { CHESS_PLAYING, CHESS_CHECKMATE, CHESS_STALEMATE,
                 CHESS_FIFTY_MOVES, CHESS_REPETITION, CHESS_NO_MATERIAL };

void chess_start(struct chess *game);
/* After setting `now` by hand (tests) */
void chess_forget(struct chess *game);

int chess_moves(const struct chess_position *position, chess_move *moves);
bool chess_is_legal(const struct chess_position *position, chess_move move);
/* Whether going there makes it another piece: the move names which */
bool chess_promotes(const struct chess_position *position, int from, int to);
bool chess_in_check(const struct chess_position *position);
void chess_play(struct chess *game, chess_move move);
/* For the player to move */
enum chess_end chess_end(const struct chess *game);

/* For a game from a file: it makes sense, and isn't over */
bool chess_can_go_on(const struct chess *game);

/* "e2e4", "e7e8q": 6 bytes */
void chess_move_text(chess_move move, char *text);
/* The legal move that such a text means, or CHESS_NO_MOVE. Without the letter
 * at the end a pawn becomes a queen. */
chess_move chess_move_from_text(const struct chess_position *position,
                                const char *text);

#endif /* CHESS_MODEL_H */
