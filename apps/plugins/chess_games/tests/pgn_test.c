/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reading PGN: whole games to their known last positions, the odd things
 * files have in them, and rubbish */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../pgn.h"
#include "../../bluetooth/chess/chess_save.h"
#include "../../bluetooth/chess/san.h"
#include "card.h"

#define FILE_MAX    (1 << 20)
#define GAMES_MAX   4096

static int failures;

#define CHECK(what) do { if (!(what)) { failures++; \
    printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #what); } } while (0)

static struct { const char *bytes; int size; int fails_at; } file;
static struct text_file text;
static struct pgn_index list;
static struct pgn_game game;
static uint32_t starts[GAMES_MAX];

/* ---- Help ---- */

static int read_file(void *context, uint32_t offset, void *to, int size)
{
    (void)context;
    if (file.fails_at && offset + size > (uint32_t)file.fails_at)
        return -1;
    if (offset >= (uint32_t)file.size)
        return 0;
    if (size > file.size - (int)offset)
        size = file.size - offset;
    memcpy(to, file.bytes + offset, size);
    return size;
}

static void open_bytes(const char *bytes, int size)
{
    file.bytes = bytes;
    file.size = size;
    file.fails_at = 0;
    text_open(&text, read_file, NULL, size);
    pgn_index_start(&list, &text, starts, GAMES_MAX);
    while (!list.list.is_done)
        pgn_index_step(&list, 7);
}

static void load(int index)
{
    pgn_game_start(&game, &text, starts[index]);
    while (!game.is_done)
        pgn_game_step(&game);
}

static void load_text(const char *bytes)
{
    open_bytes(bytes, strlen(bytes));
    CHECK(list.list.count == 1);
    load(0);
}

/* The pieces, as in FEN's first field */
static const char *board(int ply)
{
    static char fen[80];
    struct chess chess;
    char *out = fen;

    pgn_position(&game, ply, &chess);
    for (int row = 7; row >= 0; row--)
    {
        int empty = 0;

        for (int column = 0; column < 8; column++)
        {
            int piece = chess.now.square[row * 8 + column];

            if (!piece)
            {
                empty++;
                continue;
            }
            if (empty)
                *out++ = '0' + empty;
            empty = 0;
            *out++ = (piece & CHESS_BLACK ? " pnbrqk" : " PNBRQK")
                     [CHESS_KIND(piece)];
        }
        if (empty)
            *out++ = '0' + empty;
        *out++ = row ? '/' : '\0';
    }
    return fen;
}

static const char *comment(int ply)
{
    static char out[600];

    return pgn_comment(&game, ply, out, sizeof(out)) ? out : "-";
}

static const char *move_text(int ply)
{
    static char out[SAN_SIZE];
    struct chess chess;

    pgn_position(&game, ply, &chess);
    san_write(&chess, game.moves[ply], out);
    return out;
}

/* "Knight takes bishop on d7, check" */
static void say(const struct chess *before, chess_move move, char *words)
{
    static const char *const names[] = { "", "pawn", "knight", "bishop",
                                         "rook", "queen", "king" };
    struct san_parts parts;

    san_describe(before, move, &parts);
    if (parts.castling)
        words += sprintf(words, "castles on the %s's side",
                         parts.castling == SAN_KING_SIDE ? "king" : "queen");
    else if (parts.taken)
        words += sprintf(words, "%s takes %s %son %s", names[parts.kind],
                         names[parts.taken],
                         parts.in_passing ? "in passing " : "", parts.square);
    else
        words += sprintf(words, "%s to %s", names[parts.kind], parts.square);
    if (parts.promotion)
        words += sprintf(words, ", becomes a %s", names[parts.promotion]);
    strcpy(words, parts.mate ? ", checkmate" : parts.check ? ", check" : "");
}

static const char *move_words(int ply)
{
    static char out[80];
    struct chess chess;

    pgn_position(&game, ply, &chess);
    say(&chess, game.moves[ply], out);
    out[0] += 'A' - 'a';
    return out;
}

static char *read_all(const char *path, int *size)
{
    char *bytes = malloc(FILE_MAX);
    FILE *in = fopen(path, "rb");

    if (!in)
    {
        printf("no %s\n", path);
        exit(1);
    }
    *size = fread(bytes, 1, FILE_MAX, in);
    fclose(in);
    return bytes;
}

/* ---- Whole games ---- */

static void check_opera_game(void)
{
    static const char *const as_written[] = { "e4", "e5", "Nf3", "d6", "d4",
        "Bg4", "dxe5", "Bxf3", "Qxf3", "dxe5", "Bc4", "Nf6", "Qb3", "Qe7",
        "Nc3", "c6", "Bg5", "b5", "Nxb5", "cxb5", "Bxb5+", "Nbd7", "O-O-O",
        "Rd8", "Rxd7", "Rxd7", "Rd1", "Qe6", "Bxd7+", "Nxd7", "Qb8+", "Nxb8",
        "Rd8#" };

    load(0);
    CHECK(!strcmp(game.tags.white, "Morphy, Paul"));
    CHECK(!strcmp(game.tags.black, "Duke Karl / Count Isouard"));
    CHECK(!strcmp(game.tags.date, "1858.11.02"));
    CHECK(game.tags.round[0] == '\0');
    CHECK(game.tags.result == PGN_WHITE_WON);
    CHECK(game.plies == 33 && game.problem == PGN_NO_PROBLEM);
    CHECK(!strcmp(board(0), "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR"));
    CHECK(!strcmp(board(33), "1n1Rkb1r/p4ppp/4q3/4p1B1/4P3/8/PPP2PPP/2K5"));
    for (int i = 0; i < 33 && i < game.plies; i++)
        CHECK(!strcmp(move_text(i), as_written[i]));
    CHECK(!strcmp(move_words(22), "Castles on the queen's side"));
    CHECK(!strcmp(move_words(21), "Knight to d7"));
    CHECK(!strcmp(move_words(24), "Rook takes knight on d7"));
    CHECK(!strcmp(move_words(32), "Rook to d8, checkmate"));
    CHECK(!strncmp(comment(0), "Played in a box", 15));
    CHECK(!strncmp(comment(6), "This gives", 10));
    CHECK(!strcmp(comment(8), "-"));        /* it is in a variation */
    CHECK(!strcmp(comment(17), "Everything is out, and Black can hardly move."));
    CHECK(strstr(comment(31), "why pieces should be brought out quickly."));
    CHECK(game.marks[11] == 2 && game.marks[17] == 2 && game.marks[18] == 1
          && game.marks[30] == 3 && game.marks[32] == 0);
}

static void samples(const char *bytes, int size)
{
    open_bytes(bytes, size);
    CHECK(list.list.count == 2 && !list.list.is_full);
    check_opera_game();
    load(1);
    CHECK(!strcmp(game.tags.black, "Kieseritzky, Lionel"));
    CHECK(game.plies == 45 && game.problem == PGN_NO_PROBLEM);
    CHECK(!game.has_comments);
    CHECK(!strcmp(board(45),
                  "r1bk3r/p2pBpNp/n4n2/1p1NP2P/6P1/3P4/P1P1K3/q5b1"));
}

/* ---- Odd things ---- */

/* What an editor would "mend": both kinds of line end, Latin-1 beside UTF-8 */
static const char odd_file[] =
    "\xEF\xBB\xBF[Event \"The \\\"big\\\" one\"]\r\n"
    "[White \"M\xC3\xBCller, J\xC3\xB6rg\"]\r\n"
    "[Black \"Mu\xF1oz\"]\r\n"
    "[Date \"1901.??.??\"]\r\n"
    "[Result \"1/2-1/2\"]\r\n"
    "\r\n"
    "1.e4 e5 2.Nf3 (2.f4 exf4 (2...d5 {[} 3.exd5) 3.Nf3) 2...Nc6 $1 $14 ; "
    "to the end } 1-0\r\n"
    "3 Bb5 a6 {[%clk 0:01:00]} 4. Ba4 {[%cal Ga4c6] Back } {and again} "
    "1/2-1/2\r\n"
    "\r\n"
    "[White \"No event\"]\n"
    "[Black \"He said \"no\" twice\"]\n"
    "\n"
    "% this line is not chess {\n"
    "1. d4 1... d5 2. c4 dxc4 3. e4 b5 4. a4 c6 *\n"
    "\n"
    "1. f3 e5 2. g4 Qh4# 0-1\n"
    "1. e4 c5 1-0\n"
    "\n"
    "[Event \"Ending\"]\n"
    "[SetUp \"1\"]\n"
    "[FEN \"8/P6k/8/3pP3/8/8/8/K7 w - d6 0 41\"]\n"
    "[White \"?\"]\n"
    "\n"
    "41. exd6 Kg7 42. a8=N Kf7 43. d7 Ke7 44. d8Q+ *\n"
    "\n"
    "[Event \"Broken\"]\n"
    "[White \"A\"]\n"
    "\n"
    "1. e4 e5 2. Ke3 Nc6 1-0\n"
    "\n"
    "[Event \"No moves\"]\n"
    "[White \"B\"]\n"
    "[Event \"Open comment\"]\n"
    "[White \"C\"]\n"
    "\n"
    "1. e4 {never closed\n"
    "\n"
    "[Event \"After it\"]\n"
    "[White \"D\"]\n"
    "1. 0-0 e5\n"
    "[Event \"Bad position\"]\n"
    "[FEN \"8/8/8/8/8/8/8/8 w - - 0 1\"]\n"
    "\n"
    "1. e4 *\n"
    "[Event \"Cut sho";

static void check_odd_first(void)
{
    load(0);
    CHECK(!strcmp(game.tags.event, "The \"big\" one"));
    CHECK(!strcmp(game.tags.white, "M\xC3\xBCller, J\xC3\xB6rg"));
    CHECK(!strcmp(game.tags.black, "Mu\xC3\xB1oz"));    /* was Latin-1 */
    CHECK(!strcmp(game.tags.date, "1901"));
    CHECK(game.tags.result == PGN_DRAW);
    CHECK(game.plies == 7 && game.problem == PGN_NO_PROBLEM);
    CHECK(game.marks[3] == 1);
    CHECK(!strcmp(comment(4), "to the end } 1-0"));
    CHECK(!strcmp(comment(6), "-"));        /* only the clock */
    CHECK(!strcmp(comment(7), "Back and again"));
    load(1);
    CHECK(!strcmp(game.tags.black, "He said \"no\" twice"));
    CHECK(game.plies == 8 && game.problem == PGN_NO_PROBLEM);
}

static void check_odd_position(void)
{
    load(4);
    CHECK(game.tags.white[0] == '\0' && !strcmp(game.tags.event, "Ending"));
    CHECK(game.plies == 7 && game.problem == PGN_NO_PROBLEM);
    CHECK(pgn_move_number(&game, 0) == 41 && pgn_side(&game, 0) == 0);
    CHECK(!strcmp(move_text(0), "exd6"));
    CHECK(!strcmp(move_words(0), "Pawn takes pawn in passing on d6"));
    CHECK(!strcmp(move_text(2), "a8=N"));
    CHECK(!strcmp(move_words(6), "Pawn to d8, becomes a queen, check"));
    CHECK(!strcmp(board(7), "N2Q4/4k3/8/8/8/8/8/K7"));
}

static void odd(void)
{
    open_bytes(odd_file, sizeof(odd_file) - 1);
    CHECK(list.list.count == 11);
    check_odd_first();
    load(2);
    CHECK(game.plies == 4 && game.tags.result == PGN_BLACK_WON);
    CHECK(!strcmp(move_text(3), "Qh4#"));
    load(3);
    CHECK(game.plies == 2 && game.tags.result == PGN_WHITE_WON);
    check_odd_position();
    load(5);
    CHECK(game.problem == PGN_BAD_MOVE && game.plies == 2);
    CHECK(!strcmp(game.problem_word, "Ke3"));
    load(6);
    CHECK(game.plies == 0 && game.problem == PGN_NO_PROBLEM);
    load(7);
    CHECK(game.plies == 1 && !strcmp(comment(1), "never closed"));
    load(8);
    CHECK(!strcmp(game.tags.white, "D") && game.problem == PGN_BAD_MOVE);
    load(9);
    CHECK(game.problem == PGN_BAD_POSITION && game.plies == 0);
}

static void forms_of_moves(void)
{
    load_text("e4 e5 g1f3 Nb8-c6 Bf1-b5 Ng8f6 0-0 Nf6xe4 d2-d4 a6");
    CHECK(game.plies == 10 && game.problem == PGN_NO_PROBLEM);
    CHECK(!strcmp(move_text(6), "O-O") && !strcmp(move_text(7), "Nxe4"));
    load_text("1.e4 1\xE2\x80\xA6 e5 2 . Nf3 += Nc6 +- N");
    CHECK(game.plies == 4 && game.problem == PGN_BAD_MOVE);
    load_text("1. Nc3 d5 2. Nf3 d4 3. Nb1 d3 4. Nc3 c6 5. Nb5 c5 6. Nd4 *");
    CHECK(game.problem == PGN_BAD_MOVE);        /* two knights could */
    CHECK(!strcmp(game.problem_word, "Nd4"));
    /* one of the knights is pinned: the text needs no column */
    load_text("[FEN \"4k3/8/8/8/1b6/2N5/8/4K1N1 w - - 0 1\"] 1. Ne2 *");
    CHECK(game.plies == 1 && !strcmp(move_text(0), "Ne2"));
    load_text("[FEN \"4k3/8/8/8/8/R7/8/R3K3 b - - 0 9\"] 9... Kd7 10. R1a2 *");
    CHECK(game.plies == 2 && !strcmp(move_text(1), "R1a2"));
    CHECK(pgn_move_number(&game, 0) == 9 && pgn_side(&game, 0) == 1);
    CHECK(pgn_move_number(&game, 1) == 10 && pgn_side(&game, 1) == 0);
    load_text("[FEN \"6k1/8/8/8/1Q5Q/8/8/K6Q w - - 0 1\"] 1. Qh4e1 *");
    CHECK(!strcmp(move_text(0), "Qh4e1"));
}

/* ---- Sizes ---- */

static void long_game(int plies)
{
    static const char *const shuffle[] = { "Nf3 ", "Nf6 ", "Ng1 ", "Ng8 " };
    char *bytes = malloc(plies * 24 + 100);
    int size = sprintf(bytes, "[Event \"Long\"]\n\n");

    for (int i = 0; i < plies; i++)
        size += sprintf(bytes + size, "%d%s {[%%clk 1]}%s", i / 2 + 1,
                        i % 2 ? "..." : ".", shuffle[i % 4]);
    open_bytes(bytes, size);
    load(0);
    CHECK(game.plies == (plies < PGN_PLIES_MAX ? plies : PGN_PLIES_MAX));
    CHECK(game.problem == (plies > PGN_PLIES_MAX ? PGN_TOO_LONG
                                                 : PGN_NO_PROBLEM));
    CHECK(!strcmp(board(601), board(1)) && !strcmp(board(600), board(0)));
    CHECK(!game.has_comments);
    free(bytes);
}

static void many_games(void)
{
    enum { COUNT = GAMES_MAX + 3 };
    char *bytes = malloc(COUNT * 60);
    int size = 0;
    struct pgn_tags tags;

    for (int i = 0; i < COUNT; i++)
        size += sprintf(bytes + size, "[Event \"E\"]\n[White \"P%d\"]\n\n"
                        "1. e4 e5 1-0\n\n", i);
    open_bytes(bytes, size);
    CHECK(list.list.count == GAMES_MAX && list.list.is_full);
    pgn_read_tags(&text, starts[4000], &tags);
    CHECK(!strcmp(tags.white, "P4000"));
    pgn_read_tags(&text, starts[3], &tags);
    CHECK(!strcmp(tags.white, "P3"));
    file.fails_at = 50000;
    load(4000);
    CHECK(game.problem == PGN_READ_ERROR && game.plies == 0);
    free(bytes);
}

static void long_comment(void)
{
    char *bytes = malloc(FILE_MAX);
    int size = sprintf(bytes, "1. e4 {");
    char small[20];

    while (size < 20000)            /* two bytes each: pieces cut between */
        size += sprintf(bytes + size, "\xC3\xA9");
    size += sprintf(bytes + size, "} e5 *");
    open_bytes(bytes, size);
    load(0);
    CHECK(game.plies == 2 && strlen(comment(1)) == 598);
    CHECK(!strchr(comment(1), '\x82'));
    CHECK(pgn_comment(&game, 1, small, sizeof(small)) && strlen(small) == 18);
    free(bytes);
}

/* ---- Rubbish ---- */

static void read_everything(void)
{
    struct pgn_tags tags;

    for (int i = 0; i < list.list.count && i < 20; i++)
    {
        pgn_read_tags(&text, starts[i], &tags);
        load(i);
        CHECK(game.plies >= 0 && game.plies <= PGN_PLIES_MAX);
        for (int ply = 0; ply <= game.plies; ply++)
        {
            comment(ply);
            if (ply < game.plies && ply % 5 == 0)
                move_text(ply), move_words(ply);
        }
        board(game.plies);
    }
}

static void cut_short(const char *bytes, int size)
{
    for (int length = 0; length < size; length++)
    {
        char *copy = malloc(length + 1);    /* the exact size, for asan */

        memcpy(copy, bytes, length);
        open_bytes(copy, length);
        read_everything();
        free(copy);
    }
}

static void changed(const char *bytes, int size, int rounds)
{
    static const char odd_bytes[] = "{}()[];\"\\$!?*%.10-/\n\r\0\xC3\xE2 OKQ=x";
    char *copy = malloc(size);

    for (int round = 0; round < rounds; round++)
    {
        memcpy(copy, bytes, size);
        for (int i = rand() % 20; i >= 0; i--)
            copy[rand() % size] = rand() % 3
                ? odd_bytes[rand() % (sizeof(odd_bytes) - 1)] : rand();
        open_bytes(copy, size);
        read_everything();
    }
    free(copy);
}

static void random_words(int rounds)
{
    static const char *const words[] = { "[Event \"", "\"]", "\n", "{", "}",
        "(", ")", ";", "1.", "e4 ", "e5 ", "Nf3 ", "Nc6 ", "O-O ", "exd5 ",
        "a8=Q ", "1-0 ", "*", "$3", "[FEN \"", "4k3/P7/8/8/8/8/8/4K3 w - - ",
        "[%clk ", "]", "\\", "%", "\xEF\xBB\xBF", "\xFF", "d4 ", "Kxe8 ",
        "QQQQQQQQ/QQQQQQQQ/QQQQQQQQ/K6k/8/PPPPPPPP/8/pppppppp w KQkq a9 " };
    char *bytes = malloc(FILE_MAX);

    for (int round = 0; round < rounds; round++)
    {
        int size = 0;

        for (int i = rand() % 300; i > 0; i--)
            size += sprintf(bytes + size, "%s",
                            words[rand() % (sizeof(words) / sizeof(*words))]);
        open_bytes(bytes, size);
        read_everything();
        for (int i = 0; i < 3000; i++)
            bytes[i] = rand();
        open_bytes(bytes, 3000);
        read_everything();
    }
    free(bytes);
}

/* ---- Saving games ---- */

static void check_lines(void)
{
    int column = 0;

    for (int i = 0; i < card.size; i++)
    {
        column = card.bytes[i] == '\n' ? 0 : column + 1;
        CHECK(column < 80);
    }
}

static int random_game(chess_move *moves, int longest)
{
    static struct chess chess;
    chess_move legal[CHESS_MOVES_MAX];
    int plies = 0, count;

    chess_start(&chess);
    while (plies < longest && (count = chess_moves(&chess.now, legal)) > 0)
    {
        moves[plies] = legal[rand() % count];
        chess_play(&chess, moves[plies++]);
    }
    return plies;
}

/* Some random games go into one file, and all come back from it */
static void there_and_back(int longest)
{
    static chess_move moves[4][PGN_PLIES_MAX];
    static const enum pgn_result results[] = { PGN_UNKNOWN, PGN_DRAW,
                                               PGN_WHITE_WON, PGN_BLACK_WON };
    int plies[4], winners[4];

    card_empty(sizeof(card.bytes));
    for (int i = 0; i < 4; i++)
    {
        plies[i] = random_game(moves[i], 1 + rand() % longest);
        winners[i] = rand() % 4 - 2;
        CHECK(chess_save_pgn(moves[i], plies[i], "Me", "The \"\\\" one, Al",
                             winners[i]) == MP_RECORDED);
    }
    check_lines();
    open_bytes(card.bytes, card.size);
    CHECK(list.list.count == 4);
    for (int i = 0; i < list.list.count; i++)
    {
        load(i);
        CHECK(!game.problem && game.plies == plies[i]);
        CHECK(!memcmp(game.moves, moves[i], plies[i] * sizeof(chess_move)));
        CHECK(game.tags.result == results[winners[i] + 2]);
        pgn_read_tags(&text, starts[i], &game.tags);
        CHECK(game.tags.result == results[winners[i] + 2]);
        CHECK(!strcmp(game.tags.white, "Me"));
        CHECK(!strcmp(game.tags.black, "The \"\\\" one, Al"));
        CHECK(!strcmp(game.tags.date, "2026.12.23"));
    }
}

static const chess_move short_game[] = {        /* 1. e4 e5 2. Ke2 */
    CHESS_MOVE(12, 28, 0), CHESS_MOVE(52, 36, 0), CHESS_MOVE(4, 12, 0),
};

static enum mp_record_result save_short(void)
{
    return chess_save_pgn(short_game, 3, "Me", "Computer", 1);
}

static void exact_text(void)
{
    static const char expected[] = "[Event \"Casual game\"]\n[Site \"?\"]\n"
        "[Date \"????.??.??\"]\n[Round \"-\"]\n[White \"Me\"]\n"
        "[Black \"Computer\"]\n[Result \"0-1\"]\n\n1. e4 e5 2. Ke2 0-1\n";
    int year = card_today.tm_year, length = strlen(expected);

    card_empty(sizeof(card.bytes));
    card_today.tm_year = 70;                 /* nobody has set the clock */
    CHECK(save_short() == MP_RECORDED);
    CHECK(save_short() == MP_RECORDED);
    card_today.tm_year = year;
    CHECK(card.size == 2 * length + 1 && card.bytes[length] == '\n');
    CHECK(!memcmp(card.bytes, expected, length));
    CHECK(!memcmp(card.bytes + length + 1, expected, length));
}

/* Each way a card can be full, with and without a file on it */
static void full_card(void)
{
    static char before[sizeof(card.bytes)];
    int length;

    card_empty(sizeof(card.bytes));
    CHECK(save_short() == MP_RECORDED);
    length = card.size;
    memcpy(before, card.bytes, length);
    for (int room = 0; room < length; room++)
    {
        card_empty(room);
        CHECK(save_short() == MP_RECORD_NO_ROOM);
        CHECK(!card.exists && !card.is_open);
    }
    for (int more = 0; more <= length; more++)
    {
        card_empty(length);
        CHECK(save_short() == MP_RECORDED);
        card.room = length + more;
        CHECK(save_short() == MP_RECORD_NO_ROOM);
        CHECK(card.exists && !card.is_open && card.size == length
              && !memcmp(card.bytes, before, length));
    }
    card.room = sizeof(card.bytes);
    card.close_fails = true;            /* the last of it is written there */
    CHECK(save_short() == MP_RECORD_NO_ROOM && card.size == length);
    CHECK(!memcmp(card.bytes, before, length));
}

static int no_mkdir(const char *path)
{
    (void)path;
    return -1;
}

static void no_folder(void)
{
    struct plugin_api api = card_api;

    api.mkdir = no_mkdir;
    rb = &api;
    card_empty(sizeof(card.bytes));
    CHECK(save_short() == MP_RECORD_CANT_WRITE && !card.exists);
    rb = &card_api;
}

static void saving(void)
{
    for (int round = 0; round < 200; round++)
        there_and_back(300);
    there_and_back(PGN_PLIES_MAX);
    exact_text();
    full_card();
    no_folder();
}

int main(int argc, char **argv)
{
    int size;
    char *bytes;

    if (argc != 2)
        return 2;
    bytes = read_all(argv[1], &size);
    samples(bytes, size);
    odd();
    forms_of_moves();
    long_game(700);
    long_game(PGN_PLIES_MAX);
    long_game(PGN_PLIES_MAX + 1);
    many_games();
    long_comment();
    cut_short(bytes, size);
    changed(bytes, size, 1500);
    cut_short(odd_file, sizeof(odd_file) - 1);
    changed(odd_file, sizeof(odd_file) - 1, 1500);
    random_words(1500);
    saving();
    free(bytes);
    printf("pgn_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
