/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The games of an SGF file, and one way through one of them. Plain C, tested
 * natively. Long work is done in steps, for a caller that has a screen to
 * draw.
 *
 * A game is a tree of nodes, each with a move, stones set up, or only a
 * comment. The way through it goes along the first variations until another
 * is chosen. Only where its nodes are and their moves are kept in memory.
 */
#ifndef SGF_H
#define SGF_H

#include "go_board.h"
#include "sgf_text.h"

#define SGF_NODES_MAX       1500    /* on the way */
#define SGF_BRANCHES_MAX    400     /* variations that can be chosen */
#define SGF_NAME_SIZE       64

/* ---- The index ---- */

struct sgf_index
{
    struct text_index list;
    /* its own */
    struct sgf_lexer lexer;
    int depth;
};

void sgf_index_start(struct sgf_index *index, struct text_file *text,
                     uint32_t *starts, int room);
/* Reads on for `tokens` tokens */
void sgf_index_step(struct sgf_index *index, int tokens);

/* ---- What the first node says about the game ---- */

/* Empty where it says nothing */
struct sgf_info
{
    char black[SGF_NAME_SIZE], white[SGF_NAME_SIZE];
    char black_rank[12], white_rank[12], black_team[32], white_team[32];
    char event[SGF_NAME_SIZE], place[SGF_NAME_SIZE], game[SGF_NAME_SIZE];
    char date[32], round[24], result[20];
    char handicap[8], komi[8], rules[24], time[12], overtime[32];
    int columns, rows;          /* 0: larger than the board can be */
    bool is_go;                 /* SGF is for other games too */
};

void sgf_read_info(struct text_file *text, uint32_t start,
                   struct sgf_info *info);

struct sgf_result
{
    enum { SGF_UNKNOWN_END, SGF_DRAW, SGF_NO_RESULT, SGF_BLACK_WON,
           SGF_WHITE_WON } end;
    enum sgf_way { SGF_WON, SGF_BY_POINTS, SGF_BY_RESIGNATION, SGF_ON_TIME,
                   SGF_BY_FORFEIT } way;
    const char *points;         /* "3.5", in the text it was read from */
};

/* From what the file says, such as "B+3.5" */
void sgf_read_result(const char *text, struct sgf_result *result);

/* ---- A game ---- */

enum sgf_problem { SGF_NO_PROBLEM, SGF_OTHER_GAME, SGF_BIG_BOARD, SGF_TOO_LONG,
                   SGF_READ_ERROR };

struct sgf_game
{
    struct sgf_info info;
    int count;                          /* nodes on the way */
    uint32_t nodes[SGF_NODES_MAX];
    uint16_t moves[SGF_NODES_MAX];      /* sgf.c */
    struct sgf_branch { uint32_t start; uint16_t node; }
        branches[SGF_BRANCHES_MAX];     /* where each variation begins, for
                                         * the nodes that have more than one */
    int branch_count;
    bool lost_variations;               /* there was no room for all */
    bool has_comments;
    enum sgf_problem problem;           /* the way ends there */
    bool is_done;
    /* its own */
    struct sgf_lexer lexer;
    uint32_t start;
    bool at_end;                /* of the way; the rest is variations */
    int base;                   /* variations up to here are known */
    int level;                  /* the node whose variations come now */
    int depth;                  /* in one that isn't on the way */
    bool opens;                 /* the next node is a variation's first */
    struct text_writer comment_test;
};

void sgf_game_start(struct sgf_game *game, struct text_file *text,
                    uint32_t start);
/* Reads on for one token */
void sgf_game_step(struct sgf_game *game);

/* How many variations follow a node (0 if there is no choice), and which one
 * is taken, from 0 */
int sgf_variations(const struct sgf_game *game, int node, int *taken);
/* Takes another. What comes after the node is read anew: the game is not done
 * until sgf_game_step() has read it. */
void sgf_choose(struct sgf_game *game, int node, int variation);
/* What a variation begins with, for a menu: its first move, and the comment */
struct sgf_beginning
{
    enum go_stone stone;        /* GO_NONE if it has no move */
    char point[4];              /* "Q16", "" if it passes */
};
void sgf_describe(struct sgf_game *game, int node, int variation,
                  struct sgf_beginning *beginning, char *comment, int size);

/* ---- A node ---- */

void sgf_play_node(struct sgf_game *game, int node, struct go_board *board);
/* GO_NONE if it has no move */
enum go_stone sgf_mover(const struct sgf_game *game, int node);
bool sgf_is_off_board(const struct sgf_game *game, int node);
/* Moves made up to it, with it */
int sgf_move_number(const struct sgf_game *game, int node);
bool sgf_has_comment(const struct sgf_game *game, int node);
/* The node's name and its comment */
bool sgf_comment(struct sgf_game *game, int node, bool keeps_lines, char *out,
                 int size);

enum sgf_mark { SGF_NO_MARK, SGF_CIRCLE, SGF_SQUARE, SGF_TRIANGLE, SGF_CROSS,
                SGF_SELECTED, SGF_BLACK_AREA, SGF_WHITE_AREA, SGF_LABEL };

struct sgf_marks
{
    bool has_any;
    uint8_t mark[GO_BOARD_POINTS];      /* enum sgf_mark */
    char label[GO_BOARD_POINTS][4];     /* of a SGF_LABEL */
};

void sgf_read_marks(struct sgf_game *game, int node, struct sgf_marks *marks);

#endif /* SGF_H */
