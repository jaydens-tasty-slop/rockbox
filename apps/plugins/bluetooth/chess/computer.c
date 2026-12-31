/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "../../chessbox/gnuchess.h"
#include "computer.h"
#include "chess_model.h"

extern short MaxSearchDepth, Sdepth, epsquare;   /* gnuchess.c's; not in
                                                  * its header */

/* Minutes for a number of moves; Easy also looks only two moves ahead. In the
 * middle of a game it takes about half as long again. */
static const struct { short moves, minutes, depth; } levels[] = {
    { 40, 2, 2 }, { 60, 5, 29 }, { 60, 15, 29 },
    { 40, 30, 29 }, { 40, 80, 29 },
};

static char reply[8];           /* the engine's move, and a check sign */

static bool (*hurry)(void);

/* GNU Chess calls this at every node it searches. A stop is taken only once
 * the first depth is done: before that its move may not be legal. */
static void searching(void)
{
    if (Sdepth > 1 && hurry && hurry())
        timeout = true;         /* it plays its best move so far */
}

bool computer_start(int side, int level)
{
#ifdef SL6801_FAMILY   /* gnuchess.c: its tables from the audio buffer */
    if (!GNUChess_Alloc())
        return false;
#endif
    GNUChess_Initialize();
    computer = side ? black : white;
    opponent = side ? white : black;
    TCmoves = levels[level].moves;
    TCminutes = levels[level].minutes;
    TCflag = true;
    SetTimeControl();
    MaxSearchDepth = levels[level].depth;
    return true;
}

bool computer_resume(int side, int level, const struct chess_position *at)
{
    if (!computer_start(side, level))
        return false;
    for (int place = 0; place < CHESS_SQUARES; place++)
    {
        uint8_t piece = at->square[place];

        board[place] = CHESS_KIND(piece);   /* the same numbers, pawn to king */
        color[place] = !piece ? neutral : piece & CHESS_BLACK ? black : white;
    }
    InitializeStats();
    epsquare = at->en_passant;
    /* it knows only whether the king has moved */
    kingmoved[white] = !(at->castling & (CHESS_WHITE_SHORT | CHESS_WHITE_LONG));
    kingmoved[black] = !(at->castling & (CHESS_BLACK_SHORT | CHESS_BLACK_LONG));
    withbook = false;           /* its book would start the game again */
    return true;
}

bool computer_follow(int side, const char *move)
{
    char text[5];
    unsigned short engine_move;

    rb->strlcpy(text, move, sizeof(text));      /* promotions: always a queen */
    return VerifyMove(side ? black : white, text, 0, &engine_move, reply);
}

void computer_swap(int side)
{
    computer = side ? black : white;
    opponent = side ? white : black;
    Sdepth = 0;                 /* its guess at the reply is for the other */
}

void computer_think(char *move, int size, bool (*stop)(void))
{
    reply[0] = '\0';
    hurry = stop;
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);
#endif
    SelectMove(computer, 0, searching, reply);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    hurry = NULL;
    rb->strlcpy(move, reply, MIN(size, 5));
}
