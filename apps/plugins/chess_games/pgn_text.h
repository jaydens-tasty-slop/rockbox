/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A PGN file (Portable Game Notation) as a row of tokens. It is read through
 * a small window, so its size doesn't matter. Plain C, tested natively.
 *
 * Nothing in a file is an error here: what makes no sense is skipped or comes
 * out as a word, which then is no move. One token costs a bounded amount of
 * work, whatever is in the file.
 */
#ifndef PGN_TEXT_H
#define PGN_TEXT_H

#include "../game_records/text_file.h"

#define PGN_WORD_SIZE   16

enum pgn_token_type
{
    PGN_NOTHING,                /* skipped; go on */
    PGN_END,
    PGN_TAG,                    /* [Name "value"] */
    PGN_NUMBER,                 /* a move's: 12. or 12... or 12 */
    PGN_WORD,                   /* a move, one hopes */
    PGN_COMMENT,                /* a piece of one, without its braces */
    PGN_OPEN, PGN_CLOSE,        /* a variation's ( and ) */
    PGN_MARK,                   /* $1 or ! and the like */
    PGN_RESULT,
};

enum pgn_result { PGN_UNKNOWN, PGN_WHITE_WON, PGN_BLACK_WON, PGN_DRAW };

struct pgn_token
{
    enum pgn_token_type type;
    uint32_t start;             /* a comment's piece: where the comment began */
    uint32_t text;              /* a tag's value, a comment's piece */
    int length;                 /* of that */
    char word[PGN_WORD_SIZE];   /* the word, or the tag's name; cut to fit */
    int number;                 /* a mark's, or an enum pgn_result */
    bool has_dot;               /* a number's */
};

struct pgn_lexer
{
    struct text_file *text;
    uint32_t at;
    char inside;                /* '{', ';', '%' for a line to skip, or 0 */
    uint32_t comment_start;
};

void pgn_lexer_start(struct pgn_lexer *lexer, struct text_file *text,
                     uint32_t offset);
void pgn_next(struct pgn_lexer *lexer, struct pgn_token *token);

#endif /* PGN_TEXT_H */
