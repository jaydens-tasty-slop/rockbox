/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reading SGF: the ways through a game, the odd things files have in them,
 * and rubbish; and the board, against the rules of the game Go */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../bluetooth/go/go_save.h"
#include "../sgf.h"
#include "card.h"

#define FILE_MAX    (1 << 21)
#define GAMES_MAX   30000

static int failures;

#define CHECK(what) do { if (!(what)) { failures++; \
    printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #what); } } while (0)

static struct { const char *bytes; int size; int fails_at; } file;
static struct text_file text;
static struct sgf_index list;
static struct sgf_game game;
static struct go_board board;
static struct sgf_marks marks;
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
    sgf_index_start(&list, &text, starts, GAMES_MAX);
    while (!list.list.is_done)
        sgf_index_step(&list, 7);
}

static void read_all_of_it(void)
{
    while (!game.is_done)
        sgf_game_step(&game);
}

static void load(int index)
{
    sgf_game_start(&game, &text, starts[index]);
    read_all_of_it();
}

static void load_text(const char *bytes)
{
    open_bytes(bytes, strlen(bytes));
    CHECK(list.list.count == 1);
    load(0);
}

static void play_to(int node)
{
    go_board_start(&board, game.info.columns, game.info.rows);
    for (int i = 0; i <= node; i++)
        sgf_play_node(&game, i, &board);
}

/* The rows from the top: "X" Black, "O" White, "." none */
static const char *rows(void)
{
    static char out[GO_BOARD_POINTS + GO_BOARD_MAX + 1];
    char *at = out;

    for (int row = board.rows - 1; row >= 0; row--)
    {
        for (int column = 0; column < board.columns; column++)
            *at++ = ".XO"[board.point[column + row * board.columns]];
        *at++ = '/';
    }
    *at = '\0';
    return out;
}

/* The moves on the way: "B:E5 W:E7 B:- " */
static const char *way(void)
{
    static char out[SGF_NODES_MAX * 8];
    char *at = out, name[4];

    *at = '\0';
    go_board_start(&board, game.info.columns, game.info.rows);
    for (int i = 0; i < game.count; i++)
    {
        sgf_play_node(&game, i, &board);
        if (!sgf_mover(&game, i))
            continue;
        strcpy(name, "-");
        if (board.last >= 0)
            go_board_name(board.columns, board.last, name);
        at += sprintf(at, "%c:%s ", " BW"[sgf_mover(&game, i)], name);
    }
    return out;
}

static const char *comment(int node, bool keeps_lines)
{
    static char out[4000];

    sgf_comment(&game, node, keeps_lines, out, sizeof(out));
    return out;
}

/* "White G7 Quiet" */
static const char *describe(int node, int variation)
{
    static char out[80];
    struct sgf_beginning beginning;
    char comment[60];

    sgf_describe(&game, node, variation, &beginning, comment, sizeof(comment));
    snprintf(out, sizeof(out), "%s %s %s",
             beginning.stone == GO_BLACK_STONE ? "Black"
             : beginning.stone == GO_WHITE_STONE ? "White" : "",
             beginning.point, comment);
    return out;
}

static const char *words(const char *result)
{
    static const char *const ends[] = {
        [SGF_UNKNOWN_END] = "", [SGF_DRAW] = "A draw",
        [SGF_NO_RESULT] = "No result", [SGF_BLACK_WON] = "Black won",
        [SGF_WHITE_WON] = "White won",
    };
    static const char *const ways[] = {
        [SGF_WON] = "", [SGF_BY_POINTS] = " by ",
        [SGF_BY_RESIGNATION] = " by resignation", [SGF_ON_TIME] = " on time",
        [SGF_BY_FORFEIT] = " by forfeit",
    };
    static char out[60];
    struct sgf_result read;

    sgf_read_result(result, &read);
    snprintf(out, sizeof(out), "%s%s%s", ends[read.end], ways[read.way],
             read.way == SGF_BY_POINTS ? read.points : "");
    return out;
}

static char *read_whole(const char *path, int *size)
{
    FILE *from = fopen(path, "rb");
    char *bytes = malloc(FILE_MAX);

    if (!from)
    {
        printf("can't open %s\n", path);
        exit(2);
    }
    *size = fread(bytes, 1, FILE_MAX, from);
    fclose(from);
    return bytes;
}

/* ---- The samples ---- */

static void check_first_game(void)
{
    int taken;

    load(0);
    CHECK(!game.problem && game.has_comments && game.info.columns == 9);
    CHECK(!strcmp(game.info.black, "Kaori"));
    CHECK(!strcmp(game.info.white, "Ben, the Elder"));
    CHECK(!strcmp(game.info.white_rank, "1d"));
    CHECK(!strcmp(game.info.result, "W+3.5"));
    CHECK(!strcmp(game.info.komi, "6.5"));
    CHECK(!strcmp(comment(0, true), "A small game that was made up for this "
                  "viewer.\n\nIt has marks, letters and some variations."));
    CHECK(!strcmp(way(), "B:E5 W:E7 B:C6 W:G7 B:G4 W:D7 B:F4 "));
    CHECK(!strcmp(comment(4, false), "Quiet"));
    CHECK(sgf_variations(&game, 3, &taken) == 3 && taken == 0);
    CHECK(sgf_variations(&game, 2, &taken) == 0);
    CHECK(!strcmp(describe(3, 0), "White G7 Quiet"));
    CHECK(!strcmp(describe(3, 2), "White D7 "));
    sgf_read_marks(&game, 3, &marks);
    CHECK(marks.has_any && marks.mark[6 + 6 * 9] == SGF_LABEL);
    CHECK(!strcmp(marks.label[6 + 6 * 9], "A"));
    sgf_read_marks(&game, 7, &marks);
    CHECK(marks.mark[4 + 4 * 9] == SGF_TRIANGLE);
}

static void check_variations(void)
{
    int taken;

    sgf_choose(&game, 3, 1);
    CHECK(!game.is_done);
    read_all_of_it();
    CHECK(!strcmp(way(), "B:E5 W:E7 B:C6 W:G4 B:G5 W:F5 B:F6 W:F4 B:H5 "));
    CHECK(!strcmp(comment(4, false),
                  "Solid [and slow]: here a \\ stands for itself."));
    CHECK(sgf_variations(&game, 3, &taken) == 3 && taken == 1);
    CHECK(sgf_variations(&game, 5, &taken) == 2 && taken == 0);
    sgf_choose(&game, 5, 1);
    read_all_of_it();
    CHECK(!strcmp(way(), "B:E5 W:E7 B:C6 W:G4 B:G5 W:F4 B:F5 W:H5 "));
    CHECK(sgf_variations(&game, 5, &taken) == 2 && taken == 1);
    sgf_choose(&game, 3, 2);
    read_all_of_it();
    CHECK(sgf_variations(&game, 3, &taken) == 3 && taken == 2);
    CHECK(sgf_variations(&game, 5, &taken) == 0);
    CHECK(game.count == 11);
    sgf_choose(&game, 3, 0);
    read_all_of_it();
    CHECK(!strcmp(way(), "B:E5 W:E7 B:C6 W:G7 B:G4 W:D7 B:F4 "));
    sgf_choose(&game, 3, 7);            /* there is none */
    CHECK(game.is_done);
}

static void samples(const char *bytes, int size)
{
    open_bytes(bytes, size);
    CHECK(list.list.count == 3);
    check_first_game();
    check_variations();
    load(1);
    play_to(0);
    CHECK(!strcmp(rows(), "........./........./..XO...../...XO..../.XXO...../"
                          "........./........./........./........./"));
    load(2);
    CHECK(game.info.columns == 13 && game.info.rows == 9);
    CHECK(!strcmp(way(), "B:K6 W:D6 B:- W:- "));
}

/* ---- What files have in them ---- */

static void captures(void)
{
    /* a stone in the corner; then a ko, taken back at once */
    load_text("(;SZ[5]AB[bb][ca][cc]AW[da][db][dc];W[aa];B[ab];W[ee];B[ba]"
              ";W[aa];B[];W[ea])");
    play_to(4);
    CHECK(board.taken[GO_BLACK_STONE] == 1 && board.last_taken == 1);
    CHECK(!strcmp(rows(), ".XXO./XX.O./..XO./...../....O/"));
    play_to(5);
    CHECK(board.note == GO_TAKES_ITSELF);

    load_text("(;SZ[5]AB[ba][ab][bc]AW[ca][db][cc][bb];B[cb];W[bb];B[dd]"
              ";W[bb])");
    play_to(1);
    CHECK(board.taken[GO_BLACK_STONE] == 1 && board.note == GO_FINE);
    CHECK(!strcmp(rows(), ".XO../X.XO./.XO../...../...../"));
    play_to(2);
    CHECK(board.note == GO_BREAKS_KO && board.taken[GO_WHITE_STONE] == 1);
    play_to(4);
    CHECK(board.note == GO_ON_A_STONE);
    CHECK(sgf_move_number(&game, 4) == 4);
}

static void set_stones(void)
{
    load_text("(;SZ[5]AB[aa:cc]AE[bb]AW[ee];AE[aa:ea]PL[W];W[bb]AW[ea])");
    play_to(0);
    CHECK(!strcmp(rows(), "XXX../X.X../XXX../...../....O/"));
    play_to(1);
    CHECK(!strcmp(rows(), "...../X.X../XXX../...../....O/"));
    CHECK(sgf_mover(&game, 1) == GO_NONE && board.last == GO_NOWHERE);
    play_to(2);
    CHECK(!strcmp(rows(), "....O/XOX../XXX../...../....O/"));
    /* the size behind the stones; two moves in one node; off the board */
    load_text("(;AB[aa]SZ[5]W[bb];B[cc]W[dd];B[xx];W[e])");
    CHECK(!strcmp(way(), "W:B4 B:D2 B:- W:- "));
    CHECK(sgf_is_off_board(&game, 2) && !sgf_is_off_board(&game, 1));
}

static void texts(void)
{
    load_text("junk ( here (;C[a\\]b \\\\ \\\ncd\\: e\r\n\r\n\r\nf];C[ \n ]"
              ";N[Name]C[Text];C[\xE9t\xC3\xA9])");
    CHECK(!strcmp(comment(0, true), "a]b \\ cd: e\n\nf"));
    CHECK(!strcmp(comment(0, false), "a]b \\ cd: e f"));
    CHECK(!sgf_has_comment(&game, 1));
    CHECK(!strcmp(comment(2, true), "Name. Text"));
    CHECK(!strcmp(comment(3, true), "\xC3\xA9t\xC3\xA9"));
    load_text("(;GaMe[1]White[dd]LB[aa:12][bb:1234][cc:][dd]L[ee][ff])");
    CHECK(!strcmp(way(), "W:D16 "));
    sgf_read_marks(&game, 0, &marks);
    CHECK(!strcmp(marks.label[18 * 19], "12"));
    CHECK(marks.mark[1 + 17 * 19] == SGF_LABEL);
    CHECK(!strcmp(marks.label[5 + 13 * 19], "B"));
}

static void results(void)
{
    CHECK(!strcmp(words("B+R"), "Black won by resignation"));
    CHECK(!strcmp(words("W+12.5"), "White won by 12.5"));
    CHECK(!strcmp(words("W+Time"), "White won on time"));
    CHECK(!strcmp(words("B+"), "Black won"));
    CHECK(!strcmp(words("0"), "A draw") && !strcmp(words("?"), ""));
    CHECK(!strcmp(words(""), "") && !strcmp(words("B"), ""));
}

static void problems(void)
{
    static const char open[] = "(;GM[1]C[one;B[aa]\n"
                               "(;GM[1]C[two];W[bb](;B[cc]\n(;FF[4])";
    int taken;

    load_text("(;GM[2]SZ[8];B[aa])");
    CHECK(game.problem == SGF_OTHER_GAME && game.count == 0);
    load_text("(;SZ[25];B[aa])");
    CHECK(game.problem == SGF_BIG_BOARD);
    load_text("(;SZ[];B[aa])");
    CHECK(game.problem == SGF_BIG_BOARD);
    /* never closed: the next game is not lost */
    open_bytes(open, sizeof(open) - 1);
    CHECK(list.list.count == 3);
    load(0);
    CHECK(game.count == 1 && !strcmp(comment(0, false), "one;B[aa"));
    load(1);
    CHECK(game.count == 3 && sgf_variations(&game, 1, &taken) == 0);
}

/* ---- Large files ---- */

static void long_game(int nodes)
{
    char *bytes = malloc(FILE_MAX);
    int size = sprintf(bytes, "(;SZ[19]");

    for (int i = 1; i < nodes; i++)
        size += sprintf(bytes + size, ";%c[%c%c]", i % 2 ? 'B' : 'W',
                        'a' + rand() % 19, 'a' + rand() % 19);
    strcpy(bytes + size, ")");
    load_text(bytes);
    CHECK(game.count == (nodes < SGF_NODES_MAX ? nodes : SGF_NODES_MAX));
    CHECK((game.problem == SGF_TOO_LONG) == (nodes > SGF_NODES_MAX));
    play_to(game.count - 1);
    free(bytes);
}

/* A variation at every move, each inside the one before */
static void deep_game(int depth)
{
    char *bytes = malloc(FILE_MAX);
    int size = sprintf(bytes, "(;SZ[19]"), taken;

    for (int i = 0; i < depth; i++)
        size += sprintf(bytes + size, "(;B[%c%c]", 'a' + i % 19,
                        'a' + i / 19 % 19);
    for (int i = 0; i < depth; i++)
        size += sprintf(bytes + size, ")(;W[aa](;B[bb])(;B[cc]))");
    strcpy(bytes + size, ")");
    load_text(bytes);
    CHECK(!game.problem && game.count == depth + 1);
    CHECK(game.lost_variations == (depth * 2 > SGF_BRANCHES_MAX));
    CHECK(sgf_variations(&game, depth - 1, &taken) == 2);
    if (depth * 2 <= SGF_BRANCHES_MAX)
        for (int i = 0; i < depth; i++)
            CHECK(sgf_variations(&game, i, &taken) == 2 && taken == 0);
    sgf_choose(&game, depth / 2, 1);
    read_all_of_it();
    if (depth * 2 <= SGF_BRANCHES_MAX)
    {
        CHECK(game.count == depth / 2 + 3);
        CHECK(sgf_variations(&game, depth / 2 + 1, &taken) == 2);
        CHECK(sgf_variations(&game, depth / 2, &taken) == 2 && taken == 1);
        CHECK(sgf_variations(&game, 0, &taken) == 2 && taken == 0);
    }
    free(bytes);
}

static void many_games(void)
{
    char *bytes = malloc(FILE_MAX);
    int size = 0;

    for (int i = 0; i < GAMES_MAX + 5; i++)
        size += sprintf(bytes + size, "(;PB[Player %d];B[aa](;W[bb])(;W[cc]))",
                        i);
    open_bytes(bytes, size);
    CHECK(list.list.count == GAMES_MAX && list.list.is_full);
    load(20000);
    CHECK(!strcmp(game.info.black, "Player 20000") && game.count == 3);
    free(bytes);
}

/* ---- Against the game's own rules ---- */

static bool same_board(const struct go *rules)
{
    return !memcmp(rules->point, board.point, board.columns * board.rows)
           && rules->captured[GO_BLACK] == board.taken[GO_BLACK_STONE]
           && rules->captured[GO_WHITE] == board.taken[GO_WHITE_STONE];
}

static void random_play(int size, int moves)
{
    static struct go rules;

    go_start(&rules, size);
    go_board_start(&board, size, size);
    for (int i = 0; i < moves; i++)
    {
        int point = -1;

        if (board.ko >= 0)
            CHECK(go_check(&rules, board.ko) == GO_REPEATS);
        for (int tries = 0; tries < 200 && point < 0; tries++)
        {
            point = rand() % (size * size);
            if (go_check(&rules, point) != GO_LEGAL)
                point = -1;
        }
        if (point < 0)
            return;
        go_board_play(&board, point, rules.to_move == GO_BLACK
                                     ? GO_BLACK_STONE : GO_WHITE_STONE);
        go_play(&rules, point);
        CHECK(board.note == GO_FINE);
        if (!same_board(&rules))
        {
            CHECK(!"the same board");
            return;
        }
    }
}

/* ---- Saving games ---- */

static void random_game(struct go *rules, int size, int handicap, int moves)
{
    go_start(rules, size);
    go_handicap(rules, handicap);
    /* there may be no legal move left */
    for (int tries = 0; tries < 50000 && rules->moves < moves; tries++)
    {
        int point = rand() % (size * size);

        if (rand() % 20 == 0 && rules->passes == 0)
            go_pass(rules);
        else if (go_check(rules, point) == GO_LEGAL)
            go_play(rules, point);
    }
}

/* Games go into one file, and the same positions come back from it */
static void there_and_back(void)
{
    static const int sizes[] = { 9, 13, 19 };
    static struct go rules[3];

    card_empty(sizeof(card.bytes));
    for (int i = 0; i < 3; i++)
    {
        int stones = rand() % 2 ? 2 + rand() % 8 : 0;

        random_game(&rules[i], sizes[i], stones, 1 + rand() % 120);
        CHECK(go_save_sgf(&rules[i], "7.5", "Me", "A ] and \\", "W+0.5")
              == MP_RECORDED);
    }
    CHECK(!strcmp(card.path, GO_SAVE_FILE));
    open_bytes(card.bytes, card.size);
    CHECK(list.list.count == 3);
    for (int i = 0; i < list.list.count; i++)
    {
        load(i);
        CHECK(!game.problem && game.count == rules[i].moves + 1);
        play_to(game.count - 1);
        CHECK(same_board(&rules[i]));
        CHECK(sgf_mover(&game, 1) == (rules[i].handicap ? GO_WHITE_STONE
                                                        : GO_BLACK_STONE));
        CHECK(!strcmp(game.info.black, "Me"));
        CHECK(!strcmp(game.info.white, "A ] and \\"));
        CHECK(!strcmp(game.info.result, "W+0.5"));
        CHECK(!strcmp(game.info.komi, "7.5"));
        CHECK(!strcmp(game.info.date, "2026-12-23"));
        CHECK(atoi(game.info.handicap) == rules[i].handicap);
    }
}

static void longest_game(void)
{
    static struct go rules;

    card_empty(sizeof(card.bytes));
    random_game(&rules, 19, 0, GO_MOVES_MAX);
    CHECK(go_save_sgf(&rules, "0.5", "Black", "White", "") == MP_RECORDED);
    open_bytes(card.bytes, card.size);
    load(0);
    CHECK(rules.moves > 300 && game.count == rules.moves + 1 && !game.info.result[0]);
    play_to(game.count - 1);
    CHECK(same_board(&rules));
}

/* ---- Rubbish ---- */

/* Whatever is in the file, all of it can be looked at */
static void read_everything(void)
{
    char out[100];
    struct sgf_beginning beginning;
    int taken;

    for (int i = 0; i < list.list.count && i < 20; i++)
    {
        load(i);
        CHECK(game.count <= SGF_NODES_MAX);
        if (!game.info.columns)
            continue;
        go_board_start(&board, game.info.columns, game.info.rows);
        for (int node = 0; node < game.count; node++)
        {
            sgf_play_node(&game, node, &board);
            sgf_read_marks(&game, node, &marks);
            sgf_comment(&game, node, node % 2, out, 1 + node % sizeof(out));
        }
        for (int round = 0; round < 5 && game.count > 0; round++)
        {
            int node = rand() % game.count;
            int count = sgf_variations(&game, node, &taken);

            CHECK(count == 0 || taken < count);
            if (count == 0)
                continue;
            taken = rand() % count;
            sgf_describe(&game, node, taken, &beginning, out, sizeof(out));
            sgf_choose(&game, node, taken);
            read_all_of_it();
            CHECK(game.count > node);
        }
    }
}

static void cut_short(const char *bytes, int size)
{
    for (int length = 0; length < size; length++)
    {
        char *copy = malloc(length + 1);

        memcpy(copy, bytes, length);
        open_bytes(copy, length);
        read_everything();
        open_bytes(bytes, size);
        file.fails_at = length + 1;     /* a card that can't be read */
        text.window_length = 0;
        read_everything();
        free(copy);
    }
}

static void changed(const char *bytes, int size, int rounds)
{
    static const char odd_bytes[] = "()[];:\\\n\r \x80\xFF" "BWCASZabt19";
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
    static const char *const words[] = { "(;", "(", ")", ";", "\n(;GM[1]",
        "B[dd]", "W[ee]", "B[]", "W[tt]", "AB[aa:cc]", "AW[cc:aa]", "AE[zz]",
        "SZ[19]", "SZ[5]", "SZ[0:3]", "LB[aa:A]", "LB[aa", "TR[aa:ss]", "C[",
        "]", "\\", "[", "[bb]", "N[x]", "TB[aa][bb]", "L[aa][bb]", "PB[" };
    char *bytes = malloc(FILE_MAX);

    for (int round = 0; round < rounds; round++)
    {
        int size = sprintf(bytes, "(;");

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

int main(int argc, char **argv)
{
    int size;
    char *bytes;

    if (argc != 2)
        return 2;
    bytes = read_whole(argv[1], &size);
    samples(bytes, size);
    captures();
    set_stones();
    texts();
    results();
    problems();
    long_game(700);
    long_game(SGF_NODES_MAX);
    long_game(SGF_NODES_MAX + 1);
    deep_game(150);
    deep_game(SGF_BRANCHES_MAX / 2);
    deep_game(1000);
    many_games();
    for (int round = 0; round < 60; round++)
    {
        random_play(9, 300);
        random_play(13, 500);
        random_play(19, 700);
    }
    for (int round = 0; round < 200; round++)
        there_and_back();
    longest_game();
    cut_short(bytes, size);
    changed(bytes, size, 1500);
    random_words(1500);
    free(bytes);
    printf("sgf_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
