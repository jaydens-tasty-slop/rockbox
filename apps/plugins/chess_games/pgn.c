/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pgn.h"
#include "../bluetooth/chess/san.h"

#define FEN_SIZE        100     /* the longest has 92 */
#define TAGS_MAX        100     /* of a game; tokens read for a list's row */

/* ---- Where a game begins and ends ---- */

enum walk { WALK_OUTSIDE, WALK_BEGINS, WALK_INSIDE };

static bool looks_like_move(const char *word)
{
    int length = 0;
    bool has_rank = false;

    for (; word[length]; length++)
        has_rank = has_rank || (word[length] >= '1' && word[length] <= '8');
    return text_same(word, "O-O") || text_same(word, "O-O-O")
           || (has_rank && length >= 2 && length <= 8);
}

/* Between games only what is surely one begins it: text there is common */
static bool begins_game(const struct pgn_token *token)
{
    return token->type == PGN_TAG
           || (token->type == PGN_NUMBER && token->has_dot)
           || (token->type == PGN_WORD && looks_like_move(token->word));
}

/* After its last move a game has a result, or the next one's tags, or a
 * second Event if it had no moves */
static enum walk walk(struct pgn_walker *walker, const struct pgn_token *token)
{
    bool is_tag = token->type == PGN_TAG;
    bool is_event = is_tag && text_same(token->word, "Event");

    if (walker->place == PGN_BETWEEN ? begins_game(token)
        : is_tag && (walker->place == PGN_IN_MOVES
                     || (is_event && walker->has_event)))
    {
        walker->place = is_tag ? PGN_IN_TAGS : PGN_IN_MOVES;
        walker->has_event = is_event;
        walker->depth = 0;
        return WALK_BEGINS;
    }
    if (walker->place == PGN_BETWEEN)
        return WALK_OUTSIDE;
    walker->has_event = walker->has_event || is_event;
    if (token->type == PGN_OPEN)
        walker->depth++;
    else if (token->type == PGN_CLOSE && walker->depth > 0)
        walker->depth--;
    else if (token->type == PGN_RESULT && walker->depth == 0)
        walker->place = PGN_BETWEEN;
    else if (token->type == PGN_NUMBER || token->type == PGN_WORD)
        walker->place = PGN_IN_MOVES;
    return WALK_INSIDE;
}

/* ---- The index ---- */

void pgn_index_start(struct pgn_index *index, struct text_file *text,
                     uint32_t *starts, int room)
{
    index->walker = (struct pgn_walker) { .place = PGN_BETWEEN };
    text_index_start(&index->list, starts, room);
    pgn_lexer_start(&index->lexer, text, 0);
}

void pgn_index_step(struct pgn_index *index, int tokens)
{
    struct pgn_token token;

    for (; tokens > 0 && !index->list.is_done; tokens--)
    {
        pgn_next(&index->lexer, &token);
        if (token.type == PGN_END)
            index->list.is_done = true;
        else if (walk(&index->walker, &token) == WALK_BEGINS)
            text_index_add(&index->list, token.start);
    }
}

/* ---- Tags ---- */

static void copy_value(struct text_file *text, const struct pgn_token *token,
                       char *out, int size)
{
    struct text_writer writer;

    text_writer_start(&writer, out, size);
    text_write_piece(&writer, text, token->text, token->length,
                     TEXT_PGN_TAG);
    if (text_same(out, "?") || text_same(out, "-"))
        out[0] = '\0';
}

/* The part of 1858.11.?? that is known */
static void cut_date(char *date)
{
    for (int i = 0; date[i]; i++)
        if (date[i] == '?')
        {
            date[i > 0 && date[i - 1] == '.' ? i - 1 : i] = '\0';
            return;
        }
}

static enum pgn_result result_of(struct text_file *text,
                                 const struct pgn_token *tag)
{
    char value[12];

    copy_value(text, tag, value, sizeof(value));
    return text_same(value, "1-0") ? PGN_WHITE_WON
           : text_same(value, "0-1") ? PGN_BLACK_WON
           : text_same(value, "1/2-1/2") || text_same(value, "1/2") ? PGN_DRAW
           : PGN_UNKNOWN;
}

static void take_tag(struct pgn_tags *tags, struct text_file *text,
                     const struct pgn_token *token)
{
    const struct { const char *name; char *value; int size; } known[] = {
        { "White", tags->white, sizeof(tags->white) },
        { "Black", tags->black, sizeof(tags->black) },
        { "Event", tags->event, sizeof(tags->event) },
        { "Site", tags->site, sizeof(tags->site) },
        { "Opening", tags->opening, sizeof(tags->opening) },
        { "Date", tags->date, sizeof(tags->date) },
        { "Round", tags->round, sizeof(tags->round) },
        { "WhiteElo", tags->white_elo, sizeof(tags->white_elo) },
        { "BlackElo", tags->black_elo, sizeof(tags->black_elo) },
    };

    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (text_same(token->word, known[i].name))
            copy_value(text, token, known[i].value, known[i].size);
    if (text_same(token->word, "Date"))
        cut_date(tags->date);
    else if (text_same(token->word, "Result"))
        tags->result = result_of(text, token);
}

void pgn_read_tags(struct text_file *text, uint32_t start,
                   struct pgn_tags *tags)
{
    struct pgn_lexer lexer;
    struct pgn_walker walker = { .place = PGN_BETWEEN };
    struct pgn_token token;

    *tags = (struct pgn_tags) { .result = PGN_UNKNOWN };
    pgn_lexer_start(&lexer, text, start);
    for (int i = 0; i < TAGS_MAX; i++)
    {
        enum walk step;

        pgn_next(&lexer, &token);
        step = walk(&walker, &token);
        if (token.type == PGN_END || (i > 0 && step != WALK_INSIDE)
            || walker.place != PGN_IN_TAGS)
            return;
        if (token.type == PGN_TAG)
            take_tag(tags, text, &token);
    }
}

/* ---- A position from its letters ---- */

static int piece_of(char letter)
{
    static const char letters[] = "?pnbrqk";
    bool is_white = letter >= 'A' && letter <= 'Z';

    for (int kind = CHESS_PAWN; kind <= CHESS_KING; kind++)
        if (letters[kind] == (is_white ? letter - 'A' + 'a' : letter))
            return kind | (is_white ? 0 : CHESS_BLACK);
    return CHESS_NONE;
}

static const char *skip_blanks(const char *text)
{
    while (*text == ' ')
        text++;
    return text;
}

/* Eight rows of eight, from the 8th down, a king on each side */
static const char *read_board(const char *fen, struct chess_position *position)
{
    int column = 0, row = 7, kings[2] = { 0, 0 };

    for (; *fen && *fen != ' '; fen++)
    {
        int piece = piece_of(*fen);

        if (*fen == '/')
        {
            if (column != 8 || row-- == 0)
                return NULL;
            column = 0;
        }
        else if (*fen >= '1' && *fen <= '8')
            column += *fen - '0';
        else if (piece && column < 8)
        {
            position->square[row * 8 + column++] = piece;
            if (CHESS_KIND(piece) == CHESS_KING)
                kings[piece & CHESS_BLACK ? 1 : 0]++;
        }
        else
            return NULL;
        if (column > 8)
            return NULL;
    }
    return row == 0 && column == 8 && kings[0] == 1 && kings[1] == 1 ? fen
                                                                    : NULL;
}

static const char *read_castling(const char *fen,
                                 struct chess_position *position)
{
    static const char letters[] = "KQkq";       /* bits 0 to 3 */

    for (; *fen && *fen != ' '; fen++)
        for (int i = 0; i < 4; i++)
            if (letters[i] == *fen)
                position->castling |= 1 << i;
    return fen;
}

/* Only behind a pawn that has just gone two squares: the rules take a pawn
 * from there */
static const char *read_en_passant(const char *fen,
                                   struct chess_position *position)
{
    int row = position->to_move ? 2 : 5, forward = position->to_move ? 8 : -8;
    int pawn = CHESS_PAWN | (position->to_move ? 0 : CHESS_BLACK);

    if (fen[0] >= 'a' && fen[0] <= 'h' && fen[1] == '1' + row)
    {
        int square = fen[0] - 'a' + row * 8;

        if (!position->square[square]
            && position->square[square + forward] == pawn)
            position->en_passant = square;
    }
    while (*fen && *fen != ' ')
        fen++;
    return fen;
}

static const char *read_count(const char *text, int most, int *count)
{
    for (*count = 0; *text >= '0' && *text <= '9'; text++)
        if (*count <= most)
            *count = *count * 10 + *text - '0';
    if (*count > most)
        *count = most;
    return text;
}

bool pgn_read_fen(const char *fen, struct chess *chess, int *first_number)
{
    struct chess_position *position = &chess->now;
    int count;

    *position = (struct chess_position) { .en_passant = -1 };
    *first_number = 1;
    fen = read_board(skip_blanks(fen), position);
    if (!fen)
    {
        chess_start(chess);
        return false;
    }
    fen = skip_blanks(fen);
    position->to_move = *fen == 'b';
    if (*fen)
        fen++;
    fen = read_castling(skip_blanks(fen), position);
    fen = read_en_passant(skip_blanks(fen), position);
    fen = read_count(skip_blanks(fen), 100, &count);
    position->quiet = count;
    read_count(skip_blanks(fen), 9999, &count);
    if (count > 0)
        *first_number = count;
    chess_forget(chess);
    return true;
}

/* ---- A game ---- */

void pgn_game_start(struct pgn_game *game, struct text_file *text,
                    uint32_t start)
{
    game->tags = (struct pgn_tags) { .result = PGN_UNKNOWN };
    chess_start(&game->start);
    game->now = game->start;
    game->first_number = 1;
    game->plies = 0;
    game->comments[0] = 0;
    game->has_comments = game->is_done = false;
    game->problem = PGN_NO_PROBLEM;
    game->problem_word[0] = '\0';
    game->walker = (struct pgn_walker) { .place = PGN_BETWEEN };
    game->tested_comment = 0;
    text->failed = false;
    pgn_lexer_start(&game->lexer, text, start);
}

static void stop(struct pgn_game *game, enum pgn_problem problem)
{
    game->problem = problem;
    game->is_done = true;
}

static void take_game_tag(struct pgn_game *game, const struct pgn_token *token)
{
    char fen[FEN_SIZE];

    take_tag(&game->tags, game->lexer.text, token);
    if (!text_same(token->word, "FEN"))
        return;
    copy_value(game->lexer.text, token, fen, sizeof(fen));
    if (!pgn_read_fen(fen, &game->start, &game->first_number))
        stop(game, PGN_BAD_POSITION);
    game->now = game->start;
}

static void take_move(struct pgn_game *game, const struct pgn_token *token)
{
    chess_move move;

    if (!san_find(&game->now.now, token->word, &move))
    {
        for (int i = 0; i < PGN_WORD_SIZE; i++)
            game->problem_word[i] = token->word[i];
        stop(game, PGN_BAD_MOVE);
        return;
    }
    if (game->plies == PGN_PLIES_MAX)
    {
        stop(game, PGN_TOO_LONG);
        return;
    }
    chess_play(&game->now, move);
    game->marks[game->plies] = 0;
    game->moves[game->plies++] = move;
    game->comments[game->plies] = 0;
}

/* Notes where the first comment is that says something: many files have the
 * clock after every move */
static void take_comment(struct pgn_game *game, const struct pgn_token *token)
{
    if (game->comments[game->plies])
        return;
    if (token->start != game->tested_comment)
        text_writer_start(&game->comment_test, NULL, 0);
    game->tested_comment = token->start;
    text_write_piece(&game->comment_test, game->lexer.text, token->text,
                    token->length, TEXT_PGN_COMMENT);
    if (game->comment_test.has_text)
    {
        game->comments[game->plies] = token->start;
        game->has_comments = true;
    }
}

static void take_token(struct pgn_game *game, const struct pgn_token *token)
{
    switch (token->type)
    {
    case PGN_TAG:
        take_game_tag(game, token);
        break;
    case PGN_WORD:
        take_move(game, token);
        break;
    case PGN_COMMENT:
        take_comment(game, token);
        break;
    case PGN_MARK:
        if (game->plies > 0 && token->number >= 1 && token->number <= 6)
            game->marks[game->plies - 1] = token->number;
        break;
    case PGN_RESULT:
        if (token->number != PGN_UNKNOWN)
            game->tags.result = token->number;
        game->is_done = true;
        break;
    default:
        break;
    }
}

void pgn_game_step(struct pgn_game *game)
{
    struct pgn_token token;
    bool is_first = game->walker.place == PGN_BETWEEN;
    enum walk step;

    if (game->is_done)
        return;
    pgn_next(&game->lexer, &token);
    if (token.type == PGN_END)
    {
        stop(game, game->lexer.text->failed ? PGN_READ_ERROR : PGN_NO_PROBLEM);
        return;
    }
    step = walk(&game->walker, &token);
    if (step == WALK_BEGINS && !is_first)
        game->is_done = true;           /* the next game */
    else if (step != WALK_OUTSIDE && game->walker.depth == 0)
        take_token(game, &token);
}

bool pgn_comment(struct pgn_game *game, int ply, char *out, int size)
{
    struct pgn_lexer lexer;
    struct pgn_token token;
    struct text_writer writer;
    uint32_t last = game->comments[ply];
    int depth = 0;

    text_writer_start(&writer, out, size);
    if (!last)
        return false;
    pgn_lexer_start(&lexer, game->lexer.text, last);
    do
    {
        pgn_next(&lexer, &token);
        if (token.type == PGN_OPEN)
            depth++;
        else if (token.type == PGN_CLOSE && depth > 0)
            depth--;
        else if (token.type == PGN_COMMENT && depth == 0)
        {
            if (token.start != last)
            {
                writer.space_waits = true;
                writer.in_command = false;
            }
            last = token.start;
            text_write_piece(&writer, lexer.text, token.text, token.length,
                             TEXT_PGN_COMMENT);
        }
    } while (!writer.is_cut && token.type != PGN_END && token.type != PGN_TAG
             && (depth > 0 || (token.type != PGN_WORD
                               && token.type != PGN_RESULT)));
    return writer.has_text;
}

void pgn_position(const struct pgn_game *game, int ply, struct chess *chess)
{
    *chess = game->start;
    for (int i = 0; i < ply && i < game->plies; i++)
        chess_play(chess, game->moves[i]);
}

int pgn_side(const struct pgn_game *game, int ply)
{
    return (game->start.now.to_move + ply) % 2;
}

int pgn_move_number(const struct pgn_game *game, int ply)
{
    return game->first_number + (game->start.now.to_move + ply) / 2;
}

const char *pgn_mark_text(int mark)
{
    static const char *const texts[] = { "", "!", "?", "!!", "??", "!?", "?!" };

    return mark >= 1 && mark <= 6 ? texts[mark] : "";
}
