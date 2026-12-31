/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of chess (chess_model.h): move counts of known positions to a
 * depth (perft), and the ways a game ends */
#include <stdio.h>
#include <string.h>
#include "../chess/chess_model.h"

static int failures;

#define CHECK(what) do { if (!(what)) { failures++; \
    printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #what); } } while (0)

static struct chess game;

/* Forsyth-Edwards Notation: pieces, side, castling, en passant */
static void set_up(const char *fen)
{
    static const char kinds[] = " pnbrqk";
    struct chess_position *now = &game.now;
    int column = 0, row = 7;

    memset(now, 0, sizeof(*now));
    for (; *fen && *fen != ' '; fen++)
    {
        if (*fen == '/')
            row--, column = 0;
        else if (*fen >= '1' && *fen <= '8')
            column += *fen - '0';
        else
        {
            char lower = *fen | 0x20;
            int kind = (int)(strchr(kinds, lower) - kinds);
            now->square[column++ + row * 8] = kind | (*fen == lower ? CHESS_BLACK : 0);
        }
    }
    now->to_move = fen[1] == 'b';
    fen += 3;
    for (; *fen && *fen != ' '; fen++)
        now->castling |= *fen == 'K' ? CHESS_WHITE_SHORT : *fen == 'Q'
            ? CHESS_WHITE_LONG : *fen == 'k' ? CHESS_BLACK_SHORT : *fen == 'q'
            ? CHESS_BLACK_LONG : 0;
    now->en_passant = fen[1] == '-' ? -1 : fen[1] - 'a' + (fen[2] - '1') * 8;
    chess_forget(&game);
}

static long perft(const struct chess_position *position, int depth)
{
    static chess_move moves[8][CHESS_MOVES_MAX];
    int count = chess_moves(position, moves[depth]);
    long total = 0;

    if (depth == 1)
        return count;
    for (int i = 0; i < count; i++)
    {
        struct chess next = { .now = *position };

        chess_play(&next, moves[depth][i]);
        total += perft(&next.now, depth - 1);
    }
    return total;
}

static void counts(void)
{
    static const struct { const char *fen; int depth; long nodes; } known[] = {
        { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -", 4, 197281 },
        { "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -",
          3, 97862 },
        { "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -", 4, 43238 },
        { "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -",
          3, 9467 },
        { "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -", 3, 62379 },
    };

    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); i++)
    {
        long nodes;

        set_up(known[i].fen);
        nodes = perft(&game.now, known[i].depth);
        if (nodes != known[i].nodes)
            printf("perft %u: %ld, not %ld\n", i, nodes, known[i].nodes);
        CHECK(nodes == known[i].nodes);
    }
}

static chess_move move(const char *text)
{
    int promotion = text[4] == 'q' ? CHESS_QUEEN : text[4] == 'n'
                    ? CHESS_KNIGHT : CHESS_NONE;

    return CHESS_MOVE(text[0] - 'a' + (text[1] - '1') * 8,
                      text[2] - 'a' + (text[3] - '1') * 8, promotion);
}

static void play(const char *const *moves, int count)
{
    for (int i = 0; i < count; i++)
    {
        CHECK(chess_is_legal(&game.now, move(moves[i])));
        chess_play(&game, move(moves[i]));
    }
}

static void endings(void)
{
    static const char *const fools_mate[] = { "f2f3", "e7e5", "g2g4", "d8h4" };
    static const char *const knights[] = { "g1f3", "g8f6", "f3g1", "f6g8",
                                           "g1f3", "g8f6", "f3g1", "f6g8" };
    char text[6];

    chess_start(&game);
    play(fools_mate, 4);
    CHECK(chess_in_check(&game.now) && chess_end(&game) == CHESS_CHECKMATE);

    chess_start(&game);
    play(knights, 7);
    CHECK(chess_end(&game) == CHESS_PLAYING);
    play(knights + 7, 1);                   /* the start a third time */
    CHECK(chess_end(&game) == CHESS_REPETITION);

    set_up("7k/5Q2/6K1/8/8/8/8/8 b - -");
    CHECK(chess_end(&game) == CHESS_STALEMATE);
    set_up("8/8/4k3/8/2B5/8/4K3/8 w - -");
    CHECK(chess_end(&game) == CHESS_NO_MATERIAL);
    set_up("8/8/4k3/8/2B5/8/4K3/8 w - -");
    game.now.quiet = 100;
    CHECK(chess_end(&game) == CHESS_NO_MATERIAL || chess_end(&game) == CHESS_FIFTY_MOVES);
    set_up("8/8/4k3/8/2R5/8/4K3/8 w - -");
    game.now.quiet = 100;
    CHECK(chess_end(&game) == CHESS_FIFTY_MOVES);

    set_up("8/P6k/8/8/8/8/8/K7 w - -");     /* promotion: the piece chosen */
    CHECK(chess_is_legal(&game.now, move("a7a8n")));
    CHECK(!chess_is_legal(&game.now, move("a7a8")));
    chess_play(&game, move("a7a8n"));
    CHECK(game.now.square[56] == CHESS_KNIGHT);
    chess_move_text(move("a7a8q"), text);
    CHECK(strcmp(text, "a7a8q") == 0);
}

static void texts(void)
{
    static const char *const nonsense[] = { "", "e", "e2", "e2e", "e2e9",
                                            "i2i4", "E2E4", "e2e5", "a1a1" };
    char text[6];

    chess_start(&game);
    CHECK(chess_move_from_text(&game.now, "e2e4") == CHESS_MOVE(12, 28, 0));
    CHECK(chess_move_from_text(&game.now, "e2e4q") == CHESS_MOVE(12, 28, 0));
    for (unsigned i = 0; i < sizeof(nonsense) / sizeof(nonsense[0]); i++)
        CHECK(chess_move_from_text(&game.now, nonsense[i]) == CHESS_NO_MOVE);

    set_up("1n6/P6k/8/8/8/8/p7/K7 w - -");
    CHECK(chess_promotes(&game.now, 48, 56));
    CHECK(chess_promotes(&game.now, 8, 0));
    CHECK(!chess_promotes(&game.now, 0, 1));
    CHECK(chess_move_from_text(&game.now, "a7a8")
          == CHESS_MOVE(48, 56, CHESS_QUEEN));
    for (int kind = CHESS_KNIGHT; kind <= CHESS_QUEEN; kind++)
    {
        chess_move capture = CHESS_MOVE(48, 57, kind);

        chess_move_text(capture, text);
        CHECK(chess_move_from_text(&game.now, text) == capture);
    }
}

/* What a damaged file could hold */
static void damage(void)
{
    struct chess whole;

    chess_start(&whole);
    CHECK(chess_can_go_on(&whole));
#define DAMAGED(change) do { game = whole; change; \
    CHECK(!chess_can_go_on(&game)); } while (0)
    DAMAGED(game.now.to_move = 2);
    DAMAGED(game.now.castling = 16);
    DAMAGED(game.now.en_passant = -2);
    DAMAGED(game.now.en_passant = 15);
    DAMAGED(game.now.en_passant = 48);
    DAMAGED(game.seen_count = -1);
    DAMAGED(game.seen_count = 0);
    DAMAGED(game.seen_count = CHESS_SEEN_MAX + 1);
    DAMAGED(game.now.square[20] = 7);
    DAMAGED(game.now.square[20] = CHESS_BLACK);
    DAMAGED(game.now.square[20] = 16 | CHESS_PAWN);
    DAMAGED(game.now.square[20] = CHESS_KING);
    DAMAGED(game.now.square[4] = CHESS_NONE);
    DAMAGED(game.now.quiet = 100);
#undef DAMAGED
    set_up("7k/5Q2/6K1/8/8/8/8/8 b - -");       /* stalemate */
    CHECK(!chess_can_go_on(&game));
}

int main(void)
{
    counts();
    endings();
    texts();
    damage();
    printf("chess_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
