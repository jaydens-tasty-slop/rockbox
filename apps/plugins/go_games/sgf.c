/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sgf.h"

#define INFO_TOKENS_MAX 1000    /* of a first node; for a list's row */
#define SIZE_USUAL      19

/* ---- The index ---- */

void sgf_index_start(struct sgf_index *index, struct text_file *text,
                     uint32_t *starts, int room)
{
    text_index_start(&index->list, starts, room);
    sgf_lexer_start(&index->lexer, text, text_first(text));
    index->depth = 0;
}

void sgf_index_step(struct sgf_index *index, int tokens)
{
    struct sgf_token token;

    for (; tokens > 0 && !index->list.is_done; tokens--)
    {
        sgf_next(&index->lexer, &token);
        if (token.type == SGF_END)
            index->list.is_done = true;
        else if (token.type == SGF_CLOSE && index->depth > 0)
            index->depth--;
        else if (token.type != SGF_OPEN)
            continue;
        else if (token.is_game || (index->depth == 0
                                   && sgf_opens(index->lexer.text, token.start)))
        {
            text_index_add(&index->list, token.start);
            index->depth = 1;
        }
        else if (index->depth > 0)
            index->depth++;
    }
}

/* ---- Values ---- */

static void copy_value(struct text_file *text, const struct sgf_token *token,
                       char *out, int size)
{
    struct text_writer writer;

    text_writer_start(&writer, out, size);
    text_write_piece(&writer, text, token->text, token->length, TEXT_SGF);
}

/* Digits, up to 999. Moves *at behind them. */
static int read_number(struct text_file *text, uint32_t *at)
{
    int number = 0, c;

    while ((c = text_byte(text, *at)) >= '0' && c <= '9')
    {
        number = number * 10 + c - '0';
        (*at)++;
        if (number > 999)
            break;
    }
    return number;
}

/* "19", or "9:13" */
static void read_size(struct text_file *text, uint32_t at,
                      struct sgf_info *info)
{
    info->columns = info->rows = read_number(text, &at);
    if (text_byte(text, at) == ':')
    {
        at++;
        info->rows = read_number(text, &at);
    }
    if (info->columns < 1 || info->columns > GO_BOARD_MAX || info->rows < 1
        || info->rows > GO_BOARD_MAX)
        info->columns = info->rows = 0;
}

static bool same_name(const struct sgf_token *token, const char *name)
{
    return text_same(token->name, name);
}

/* ---- The first node ---- */

static void take_info(struct sgf_info *info, struct text_file *text,
                      const struct sgf_token *token)
{
    const struct { const char *name; char *value; int size; } known[] = {
        { "PB", info->black, sizeof(info->black) },
        { "PW", info->white, sizeof(info->white) },
        { "BR", info->black_rank, sizeof(info->black_rank) },
        { "WR", info->white_rank, sizeof(info->white_rank) },
        { "BT", info->black_team, sizeof(info->black_team) },
        { "WT", info->white_team, sizeof(info->white_team) },
        { "EV", info->event, sizeof(info->event) },
        { "PC", info->place, sizeof(info->place) },
        { "GN", info->game, sizeof(info->game) },
        { "DT", info->date, sizeof(info->date) },
        { "RO", info->round, sizeof(info->round) },
        { "RE", info->result, sizeof(info->result) },
        { "HA", info->handicap, sizeof(info->handicap) },
        { "KM", info->komi, sizeof(info->komi) },
        { "RU", info->rules, sizeof(info->rules) },
        { "TM", info->time, sizeof(info->time) },
        { "OT", info->overtime, sizeof(info->overtime) },
    };
    uint32_t at = token->text;

    if (!token->begins || token->number > 0)
        return;
    if (same_name(token, "SZ"))
        read_size(text, at, info);
    else if (same_name(token, "GM"))
        info->is_go = read_number(text, &at) == 1;
    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (same_name(token, known[i].name))
            copy_value(text, token, known[i].value, known[i].size);
}

void sgf_read_info(struct text_file *text, uint32_t start,
                   struct sgf_info *info)
{
    struct sgf_lexer lexer;
    struct sgf_token token;
    int nodes = 0;

    *info = (struct sgf_info) { .columns = SIZE_USUAL, .rows = SIZE_USUAL,
                                .is_go = true };
    sgf_lexer_start(&lexer, text, start + 1);
    for (int i = 0; i < INFO_TOKENS_MAX; i++)
    {
        sgf_next(&lexer, &token);
        if (token.type == SGF_NODE)
            nodes++;
        if (nodes > 1 || token.type == SGF_END || token.type == SGF_OPEN
            || token.type == SGF_CLOSE)
            return;
        if (token.type == SGF_VALUE)
            take_info(info, text, &token);
    }
}

void sgf_read_result(const char *text, struct sgf_result *result)
{
    static const struct { const char *text; enum sgf_way way; } ways[] = {
        { "R", SGF_BY_RESIGNATION }, { "Resign", SGF_BY_RESIGNATION },
        { "T", SGF_ON_TIME }, { "Time", SGF_ON_TIME },
        { "F", SGF_BY_FORFEIT }, { "Forfeit", SGF_BY_FORFEIT },
        { "", SGF_WON },
    };

    *result = (struct sgf_result) { .end = SGF_UNKNOWN_END };
    if (text_same(text, "0") || text_same(text, "Draw"))
        result->end = SGF_DRAW;
    if (text_same(text, "Void"))
        result->end = SGF_NO_RESULT;
    if ((text[0] != 'B' && text[0] != 'W') || text[1] != '+')
        return;
    result->end = text[0] == 'B' ? SGF_BLACK_WON : SGF_WHITE_WON;
    result->way = SGF_BY_POINTS;
    result->points = text + 2;
    for (unsigned i = 0; i < sizeof(ways) / sizeof(ways[0]); i++)
        if (text_same(result->points, ways[i].text))
            result->way = ways[i].way;
}

/* ---- Points ---- */

/* What a move is kept as: the stone, the point, and what is known of its
 * node */
#define MOVE_POINT      0x01FF
#define MOVE_PASS       0x01FF
#define MOVE_OFF_BOARD  0x01FE
#define MOVE_STONE(move)    ((enum go_stone)((move) >> 9 & 3))
#define MOVE_OF(stone, point)   ((stone) << 9 | (point))
#define NODE_READ_AGAIN 0x0800  /* sets stones up: it is played from the file */
#define NODE_COMMENT    0x1000
#define NODE_BRANCHES   0x2000

static int coordinate(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' : c >= 'A' && c <= 'Z' ? c - 'A' + 26
                                                                 : -1;
}

/* "dq", from the upper left. MOVE_OFF_BOARD if it makes no sense. */
static int read_point(const struct sgf_game *game, uint32_t at)
{
    struct text_file *text = game->lexer.text;
    int x = coordinate(text_byte(text, at));
    int y = coordinate(text_byte(text, at + 1));

    if (x < 0 || y < 0 || x >= game->info.columns || y >= game->info.rows)
        return MOVE_OFF_BOARD;
    return x + (game->info.rows - 1 - y) * game->info.columns;
}

/* Nothing is a pass, and so is "tt": there was no other way to write one */
static int read_move_point(const struct sgf_game *game,
                           const struct sgf_token *token)
{
    struct text_file *text = game->lexer.text;
    uint32_t at = token->text, end = at + token->length;

    while (at < end && text_byte(text, at) <= ' ')
        at++;
    if (at == end || text_follows(text, at, "tt"))
        return MOVE_PASS;
    return read_point(game, at);
}

/* The points of "dq", or of "aa:cc": the corners of a rectangle */
struct area { int left, right, low, high; };

static bool read_area(const struct sgf_game *game,
                      const struct sgf_token *token, struct area *area)
{
    int columns = game->info.columns;
    int first = read_point(game, token->text), second = first;

    if (token->length >= 5
        && text_byte(game->lexer.text, token->text + 2) == ':')
        second = read_point(game, token->text + 3);
    if (!token->begins || first == MOVE_OFF_BOARD || second == MOVE_OFF_BOARD)
        return false;
    area->left = first % columns;
    area->right = second % columns;
    area->high = first / columns;
    area->low = second / columns;
    return true;
}

/* ---- The way through a game ---- */

static void stop(struct sgf_game *game, enum sgf_problem problem)
{
    game->problem = problem;
    game->is_done = true;
}

void sgf_game_start(struct sgf_game *game, struct text_file *text,
                    uint32_t start)
{
    sgf_read_info(text, start, &game->info);
    sgf_lexer_start(&game->lexer, text, start + 1);
    game->start = start;
    game->count = game->branch_count = game->depth = 0;
    game->has_comments = game->is_done = game->at_end = game->opens = false;
    game->lost_variations = false;
    game->base = game->level = -1;
    game->problem = SGF_NO_PROBLEM;
    if (!game->info.is_go)
        stop(game, SGF_OTHER_GAME);
    else if (!game->info.columns)
        stop(game, SGF_BIG_BOARD);
}

/* The last node up to `node` where the way went into brackets */
static int branch_node(const struct sgf_game *game, int node)
{
    while (node >= 0 && !(game->moves[node] & NODE_BRANCHES))
        node--;
    return node;
}

/* Another variation after the node `level`. With the first of them the one
 * that is on the way is noted too. */
static void add_branch(struct sgf_game *game, uint32_t start)
{
    int node = game->level, taken;
    bool is_first = sgf_variations(game, node, &taken) == 0;

    if (game->branch_count + 1 + is_first > SGF_BRANCHES_MAX)
    {
        game->lost_variations = true;
        return;
    }
    if (is_first)
        game->branches[game->branch_count++] = (struct sgf_branch) {
            game->nodes[node + 1], node };
    game->branches[game->branch_count++] = (struct sgf_branch) { start, node };
}

static void take_node(struct sgf_game *game, uint32_t start)
{
    if (game->at_end)
    {
        if (game->opens && game->level + 1 < game->count)
            add_branch(game, start);
        game->opens = false;
        return;
    }
    if (game->count == SGF_NODES_MAX)
    {
        stop(game, SGF_TOO_LONG);
        return;
    }
    game->moves[game->count] = MOVE_OF(GO_NONE, 0);
    game->nodes[game->count++] = start;
}

static void take_open(struct sgf_game *game)
{
    game->opens = game->at_end && game->depth == 0;
    if (game->at_end)
        game->depth++;
    else if (game->count > 0)
        game->moves[game->count - 1] |= NODE_BRANCHES;
}

static void take_close(struct sgf_game *game)
{
    game->opens = false;
    if (game->depth > 0)
    {
        game->depth--;
        return;
    }
    game->level = branch_node(game, game->at_end ? game->level - 1
                                                 : game->count - 1);
    game->at_end = true;
    if (game->level <= game->base)
        game->is_done = true;
}

static bool sets_up(const struct sgf_token *token)
{
    return same_name(token, "AB") || same_name(token, "AW")
           || same_name(token, "AE");
}

/* The colour of a move, or GO_NONE */
static enum go_stone move_of(const struct sgf_token *token)
{
    if (!token->begins)
        return GO_NONE;
    return same_name(token, "B") ? GO_BLACK_STONE
           : same_name(token, "W") ? GO_WHITE_STONE : GO_NONE;
}

/* A comment may be only spaces */
static void take_comment(struct sgf_game *game, const struct sgf_token *token,
                         uint16_t *move)
{
    if (token->begins)
        text_writer_start(&game->comment_test, NULL, 0);
    text_write_piece(&game->comment_test, game->lexer.text, token->text,
                     token->length, TEXT_SGF);
    if (!game->comment_test.has_text)
        return;
    *move |= NODE_COMMENT;
    game->has_comments = true;
}

static void take_value(struct sgf_game *game, const struct sgf_token *token)
{
    enum go_stone stone = move_of(token);
    uint16_t *move = &game->moves[game->count - 1];

    if (stone && !MOVE_STONE(*move))
        *move |= MOVE_OF(stone, read_move_point(game, token));
    else if (stone || sets_up(token))
        *move |= NODE_READ_AGAIN;
    else if (same_name(token, "C") || same_name(token, "N"))
        take_comment(game, token, move);
}

void sgf_game_step(struct sgf_game *game)
{
    struct sgf_token token;

    if (game->is_done)
        return;
    sgf_next(&game->lexer, &token);
    switch (token.type)
    {
    case SGF_END:
        stop(game, game->lexer.text->failed ? SGF_READ_ERROR : SGF_NO_PROBLEM);
        break;
    case SGF_OPEN:
        if (token.is_game && token.start != game->start)
            game->is_done = true;       /* this one was never closed */
        else
            take_open(game);
        break;
    case SGF_CLOSE:
        take_close(game);
        break;
    case SGF_NODE:
        if (game->depth == 0 || game->opens)
            take_node(game, token.start);
        break;
    case SGF_VALUE:
        if (!game->at_end && game->count > 0)
            take_value(game, &token);
        break;
    default:
        break;
    }
}

/* ---- Variations ---- */

/* The place in branches[], or -1 */
static int find_branch(const struct sgf_game *game, int node, int variation)
{
    for (int i = 0; i < game->branch_count; i++)
        if (game->branches[i].node == node && variation-- == 0)
            return i;
    return -1;
}

int sgf_variations(const struct sgf_game *game, int node, int *taken)
{
    int count = 0;

    *taken = 0;
    for (int i = 0; i < game->branch_count; i++)
    {
        if (game->branches[i].node != node)
            continue;
        if (node + 1 < game->count
            && game->branches[i].start == game->nodes[node + 1])
            *taken = count;
        count++;
    }
    return count;
}

void sgf_choose(struct sgf_game *game, int node, int variation)
{
    int branch = find_branch(game, node, variation), kept = 0;
    uint32_t start;

    if (branch < 0)
        return;
    start = game->branches[branch].start;
    for (int i = 0; i < game->branch_count; i++)
        if (game->branches[i].node <= node)
            game->branches[kept++] = game->branches[i];
    game->branch_count = kept;
    game->count = node + 1;
    game->base = game->level = node;
    game->depth = 0;
    game->at_end = game->opens = game->is_done = false;
    game->problem = SGF_NO_PROBLEM;
    sgf_lexer_start(&game->lexer, game->lexer.text, start);
}

/* ---- A node's properties ---- */

struct reader { struct sgf_lexer lexer; struct sgf_token token; };

static void reader_start(struct reader *reader, const struct sgf_game *game,
                         uint32_t start)
{
    sgf_lexer_start(&reader->lexer, game->lexer.text, start + 1);
}

/* Its next value; false after the last */
static bool next_value(struct reader *reader)
{
    do
        sgf_next(&reader->lexer, &reader->token);
    while (reader->token.type == SGF_NOTHING);
    return reader->token.type == SGF_VALUE;
}

static void play_move(struct go_board *board, enum go_stone stone, int point)
{
    if (point == MOVE_PASS || point == MOVE_OFF_BOARD)
        go_board_pass(board);
    else
        go_board_play(board, point, stone);
}

static void set_up(const struct sgf_game *game, const struct sgf_token *token,
                   struct go_board *board)
{
    enum go_stone stone = token->name[1] == 'B' ? GO_BLACK_STONE
                          : token->name[1] == 'W' ? GO_WHITE_STONE : GO_NONE;
    struct area area;

    if (!read_area(game, token, &area))
        return;
    for (int row = area.low; row <= area.high; row++)
        for (int column = area.left; column <= area.right; column++)
            go_board_set(board, column + row * board->columns, stone);
}

void sgf_play_node(struct sgf_game *game, int node, struct go_board *board)
{
    uint16_t move = game->moves[node];
    struct reader reader;

    if (!(move & NODE_READ_AGAIN))
    {
        if (MOVE_STONE(move))
            play_move(board, MOVE_STONE(move), move & MOVE_POINT);
        else
            go_board_pass(board);       /* there is no last move here */
        return;
    }
    go_board_pass(board);
    reader_start(&reader, game, game->nodes[node]);
    while (next_value(&reader))
        if (move_of(&reader.token))
            play_move(board, move_of(&reader.token),
                      read_move_point(game, &reader.token));
        else if (sets_up(&reader.token))
            set_up(game, &reader.token, board);
}

enum go_stone sgf_mover(const struct sgf_game *game, int node)
{
    return MOVE_STONE(game->moves[node]);
}

bool sgf_is_off_board(const struct sgf_game *game, int node)
{
    return sgf_mover(game, node)
           && (game->moves[node] & MOVE_POINT) == MOVE_OFF_BOARD;
}

int sgf_move_number(const struct sgf_game *game, int node)
{
    int number = 0;

    for (int i = 0; i <= node; i++)
        number += sgf_mover(game, i) != GO_NONE;
    return number;
}

/* ---- Its comment ---- */

bool sgf_has_comment(const struct sgf_game *game, int node)
{
    return game->moves[node] & NODE_COMMENT;
}

/* One of the node's texts, behind what the writer has. A writer that only
 * tests goes no further than it must. */
static void write_property(const struct sgf_game *game, uint32_t node,
                           const char *name, struct text_writer *writer)
{
    struct reader reader;

    reader_start(&reader, game, node);
    while (!writer->is_cut && (writer->out || !writer->has_text)
           && next_value(&reader))
        if (same_name(&reader.token, name))
            text_write_piece(writer, game->lexer.text, reader.token.text,
                             reader.token.length, TEXT_SGF);
}

static bool has_property(const struct sgf_game *game, uint32_t node,
                         const char *name)
{
    struct text_writer test;

    text_writer_start(&test, NULL, 0);
    write_property(game, node, name, &test);
    return test.has_text;
}

static void write_comment(const struct sgf_game *game, uint32_t node,
                          struct text_writer *writer)
{
    write_property(game, node, "N", writer);
    if (has_property(game, node, "N") && has_property(game, node, "C"))
        text_write_string(writer, ". ");
    write_property(game, node, "C", writer);
}

bool sgf_comment(struct sgf_game *game, int node, bool keeps_lines, char *out,
                 int size)
{
    struct text_writer writer;

    text_writer_start(&writer, out, size);
    writer.keeps_lines = keeps_lines;
    if (sgf_has_comment(game, node))
        write_comment(game, game->nodes[node], &writer);
    return writer.has_text;
}

void sgf_describe(struct sgf_game *game, int node, int variation,
                  struct sgf_beginning *beginning, char *comment, int size)
{
    int branch = find_branch(game, node, variation), point;
    struct text_writer writer;
    struct reader reader;
    uint32_t start;

    *beginning = (struct sgf_beginning) { .stone = GO_NONE };
    text_writer_start(&writer, comment, size);
    if (branch < 0)
        return;
    start = game->branches[branch].start;
    reader_start(&reader, game, start);
    while (next_value(&reader))
    {
        if (!move_of(&reader.token))
            continue;
        beginning->stone = move_of(&reader.token);
        point = read_move_point(game, &reader.token);
        if (point < GO_BOARD_POINTS)
            go_board_name(game->info.columns, point, beginning->point);
        break;
    }
    write_comment(game, start, &writer);
}

/* ---- Its marks ---- */

static enum sgf_mark mark_of(const struct sgf_token *token)
{
    static const struct { const char *name; enum sgf_mark mark; } known[] = {
        { "CR", SGF_CIRCLE }, { "SQ", SGF_SQUARE }, { "TR", SGF_TRIANGLE },
        { "MA", SGF_CROSS }, { "M", SGF_CROSS }, { "SL", SGF_SELECTED },
        { "TB", SGF_BLACK_AREA }, { "TW", SGF_WHITE_AREA },
        { "LB", SGF_LABEL }, { "L", SGF_LABEL },
    };

    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (same_name(token, known[i].name))
            return known[i].mark;
    return SGF_NO_MARK;
}

/* "dq:A"; in the older L[dq][dp] the letters follow from the order */
static void read_label(struct sgf_game *game, const struct sgf_token *token,
                       struct sgf_marks *marks)
{
    int point = read_point(game, token->text);
    struct sgf_token rest = *token;

    if (!token->begins || point == MOVE_OFF_BOARD)
        return;
    if (same_name(token, "L"))
    {
        marks->label[point][0] = 'A' + token->number % 26;
        marks->label[point][1] = '\0';
    }
    else
    {
        if (token->length < 4)
            return;
        rest.text += 3;
        rest.length -= 3;
        copy_value(game->lexer.text, &rest, marks->label[point],
                   sizeof(marks->label[point]));
    }
    marks->mark[point] = SGF_LABEL;
}

void sgf_read_marks(struct sgf_game *game, int node, struct sgf_marks *marks)
{
    struct reader reader;
    struct area area;

    marks->has_any = false;
    for (int i = 0; i < GO_BOARD_POINTS; i++)
        marks->mark[i] = SGF_NO_MARK;
    reader_start(&reader, game, game->nodes[node]);
    while (next_value(&reader))
    {
        enum sgf_mark mark = mark_of(&reader.token);

        if (mark == SGF_NO_MARK)
            continue;
        marks->has_any = true;
        if (mark == SGF_LABEL)
            read_label(game, &reader.token, marks);
        else if (read_area(game, &reader.token, &area))
            for (int row = area.low; row <= area.high; row++)
                for (int column = area.left; column <= area.right; column++)
                    marks->mark[column + row * game->info.columns] = mark;
    }
}
