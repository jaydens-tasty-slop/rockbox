/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An SGF file (Smart Game Format) as a row of tokens. Plain C, tested
 * natively.
 *
 * As with PGN nothing in a file is an error here, and one token costs a
 * bounded amount of work: long values come in pieces.
 */
#ifndef SGF_TEXT_H
#define SGF_TEXT_H

#include "../game_records/text_file.h"

enum sgf_token_type
{
    SGF_NOTHING,                /* skipped; go on */
    SGF_END,
    SGF_OPEN, SGF_CLOSE,        /* a game's or variation's ( and ) */
    SGF_NODE,                   /* ; */
    SGF_VALUE,                  /* a piece of a property's [value] */
};

struct sgf_token
{
    enum sgf_token_type type;
    uint32_t start;
    char name[4];               /* the value's property: capitals, cut at 3 */
    uint32_t text;              /* a value's piece */
    int length;
    bool begins, ends;          /* the value */
    int number;                 /* of the value, from 0 */
    bool is_game;               /* ( is the start of a game for certain */
};

struct sgf_lexer
{
    struct text_file *text;
    uint32_t at;
    char name[4];
    bool in_value;
    int number;
};

void sgf_lexer_start(struct sgf_lexer *lexer, struct text_file *text,
                     uint32_t offset);
void sgf_next(struct sgf_lexer *lexer, struct sgf_token *token);

/* Is there a ( here with a node behind it? */
bool sgf_opens(struct text_file *text, uint32_t at);

#endif /* SGF_TEXT_H */
