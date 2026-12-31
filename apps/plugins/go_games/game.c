/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game: the way through it, and what is said about each node */
#include "go_games.h"
#include "lang.h"

#define WAYS_SHOWN  20          /* in the menu of variations */

static struct sgf_game game;
static int node;                /* that the board shows */

/* ---- Reading and moving ---- */

void game_start(uint32_t start)
{
    int columns, rows;

    sgf_game_start(&game, &records_text, start);
    columns = game.info.columns ? game.info.columns : GO_BOARD_MAX;
    rows = game.info.columns ? game.info.rows : GO_BOARD_MAX;
    go_board_start(&board, columns, rows);
    board_view.columns = columns;
    board_view.rows = rows;
    node = -1;
}

void game_step(void)
{
    sgf_game_step(&game);
}

bool game_is_read(void)
{
    return game.is_done;
}

int game_last_node(void)
{
    return MAX(game.count - 1, 0);
}

/* Back is from the start again: that is exact, and quick enough. What was
 * read of the first node may have been only a part. */
void game_set_node(int target)
{
    if (target <= node)
    {
        go_board_start(&board, board.columns, board.rows);
        node = -1;
    }
    while (node < target && node < game.count - 1)
        sgf_play_node(&game, ++node, &board);
    if (node >= 0)
        sgf_read_marks(&game, node, &board_marks);
    else
        rb->memset(&board_marks, 0, sizeof(board_marks));
    board_changed();
}

/* ---- Texts ---- */

/* "Black Q16"; `point` is "" if the player passes */
static void write_player_move(char *out, int size, enum go_stone stone,
                              const char *point)
{
    bool is_black = stone == GO_BLACK_STONE;

    if (point[0])
        ui_format(out, size, ui_tr(is_black ? GO_BLACK_PLAYS : GO_WHITE_PLAYS),
                  point);
    else
        rb->strlcpy(out, ui_tr(is_black ? GO_BLACK_PASSES : GO_WHITE_PASSES),
                    size);
}

static void write_move(int at, struct records_texts *texts)
{
    enum go_stone stone = sgf_mover(&game, at);
    int number = sgf_move_number(&game, at);
    char point[4] = "";

    if (stone == GO_NONE)
    {
        rb->snprintf(texts->latest, sizeof(texts->latest), 
                     ui_plural(GO_AFTER_MOVES, number), number);
        return;
    }
    rb->snprintf(texts->earlier, sizeof(texts->earlier), "%d.", number);
    if (sgf_is_off_board(&game, at))
    {
        rb->strlcpy(texts->latest, ui_tr(stone == GO_BLACK_STONE
                                         ? GO_BLACK_OFF_BOARD
                                         : GO_WHITE_OFF_BOARD),
                    sizeof(texts->latest));
        return;
    }
    if (board.last >= 0)
        go_board_name(board.columns, board.last, point);
    write_player_move(texts->latest, sizeof(texts->latest), stone, point);
}

static void write_count(char *text, int size)
{
    int count = sgf_move_number(&game, game.count - 1);

    if (!game.is_done)
        rb->strlcpy(text, ui_tr(RECORDS_READING), size);
    else
        rb->snprintf(text, size, ui_plural(GO_COUNT_MOVES, count), count);
}

/* Sentences: each with a space before the next */
static void add_sentence(struct text_writer *writer, const char *text)
{
    if (!text[0])
        return;
    text_write_string(writer, text);
    text_write_string(writer, ". ");
}

static ui_text_id problem_text(void)
{
    static const ui_text_id texts[] = {
        [SGF_OTHER_GAME] = GO_OTHER_GAME, [SGF_BIG_BOARD] = GO_BIG_BOARD,
        [SGF_TOO_LONG] = GO_TOO_LONG, [SGF_READ_ERROR] = RECORDS_REST_UNREAD,
    };

    return texts[game.problem];
}

/* "Black won by 3.5"; "" if it isn't known */
static void write_result(char *out, int size)
{
    static const ui_text_id black_won[] = {
        [SGF_WON] = GO_BLACK_WON, [SGF_BY_POINTS] = GO_BLACK_BY_POINTS,
        [SGF_BY_RESIGNATION] = GO_BLACK_BY_RESIGNATION,
        [SGF_ON_TIME] = GO_BLACK_ON_TIME,
        [SGF_BY_FORFEIT] = GO_BLACK_BY_FORFEIT,
    };
    static const ui_text_id white_won[] = {
        [SGF_WON] = GO_WHITE_WON, [SGF_BY_POINTS] = GO_WHITE_BY_POINTS,
        [SGF_BY_RESIGNATION] = GO_WHITE_BY_RESIGNATION,
        [SGF_ON_TIME] = GO_WHITE_ON_TIME,
        [SGF_BY_FORFEIT] = GO_WHITE_BY_FORFEIT,
    };
    struct sgf_result result;

    sgf_read_result(game.info.result, &result);
    if (result.end == SGF_UNKNOWN_END)
        out[0] = '\0';
    else if (result.end == SGF_DRAW || result.end == SGF_NO_RESULT)
        rb->strlcpy(out, ui_tr(result.end == SGF_DRAW ? GO_DRAW
                                                      : GO_NO_RESULT), size);
    else
        ui_format(out, size, ui_tr(result.end == SGF_BLACK_WON
                                   ? black_won[result.way]
                                   : white_won[result.way]), result.points);
}

/* A result is that of the main line */
static bool is_main_line(void)
{
    int taken;

    for (int i = 0; i < game.branch_count; i++)
    {
        sgf_variations(&game, game.branches[i].node, &taken);
        if (taken > 0)
            return false;
    }
    return true;
}

static void write_end(struct text_writer *writer)
{
    char words[96];

    write_result(words, sizeof(words));
    if (game.problem)
        add_sentence(writer, ui_tr(problem_text()));
    else if (!is_main_line())
        add_sentence(writer, ui_tr(GO_END_OF_VARIATION));
    else
        add_sentence(writer, words[0] ? words : ui_tr(RECORDS_THE_END));
}

static void write_move_note(struct text_writer *writer)
{
    static const ui_text_id notes[] = {
        [GO_ON_A_STONE] = GO_NOTE_ON_A_STONE, [GO_BREAKS_KO] = GO_NOTE_KO,
        [GO_TAKES_ITSELF] = GO_NOTE_NO_LIBERTIES,
    };
    char text[64];

    if (board.note != GO_FINE)
        add_sentence(writer, ui_tr(notes[board.note]));
    if (board.last_taken == 0)
        return;
    rb->snprintf(text, sizeof(text), 
                 ui_plural(GO_TAKES, board.last_taken), board.last_taken);
    add_sentence(writer, text);
}

static void write_occasion(struct text_writer *writer)
{
    char text[64];

    add_sentence(writer, game.info.event[0] ? game.info.event
                                            : game.info.game);
    add_sentence(writer, game.info.date);
    if (!game.info.handicap[0] || text_same(game.info.handicap, "0"))
        return;
    ui_format(text, sizeof(text), ui_tr(GO_HANDICAP_OF), game.info.handicap);
    add_sentence(writer, text);
}

/* A small screen has no room for it beside the names */
static void write_taken(struct text_writer *writer)
{
    char text[96];

    if (!UI_SMALL || (!board.taken[GO_BLACK_STONE]
                      && !board.taken[GO_WHITE_STONE]))
        return;
    rb->snprintf(text, sizeof(text), ui_tr(GO_TAKEN),
                 board.taken[GO_BLACK_STONE], board.taken[GO_WHITE_STONE]);
    add_sentence(writer, text);
}

/* A comment may be cut: all the rest comes before it */
void game_write_texts(int at, struct records_texts *texts)
{
    struct text_writer writer;
    char text[64];
    int ways, taken;

    text_writer_start(&writer, texts->caption, sizeof(texts->caption));
    if (at > 0)
    {
        write_move(at, texts);
        rb->snprintf(texts->spoken, sizeof(texts->spoken), "%s %s",
                     texts->earlier, texts->latest);
    }
    else
        write_count(texts->latest, sizeof(texts->latest));
    if (at < game.count)
        texts->has_comment = sgf_has_comment(&game, at);
    ways = sgf_variations(&game, at, &taken);
    if (game.is_done && at >= game.count - 1)
        write_end(&writer);
    write_move_note(&writer);
    if (game.is_done && ways > 1)
    {
        rb->snprintf(text, sizeof(text), ui_plural(GO_WAYS, ways), ways);
        add_sentence(&writer, text);
    }
    if (at == 0 && game.lost_variations)
        add_sentence(&writer, ui_tr(GO_LOST_VARIATIONS));
    if (!texts->has_comment)
    {
        if (at == 0 && !game.problem)
            write_occasion(&writer);
        write_taken(&writer);
        return;
    }
    if (writer.length > 0)
        texts->caption[writer.length++] = ' ';
    sgf_comment(&game, at, false, texts->caption + writer.length,
                sizeof(texts->caption) - writer.length);
}

bool game_read_comment(int at, char *out, int size)
{
    return sgf_comment(&game, at, true, out, size);
}

bool game_has_long_texts(void)
{
    return game.has_comments || game.problem;
}

/* ---- The players ---- */

/* 0 is White here: the light pieces */
void game_read_name(int side, char *name, int size)
{
    const char *rank = side ? game.info.black_rank : game.info.white_rank;
    const char *player = side ? game.info.black : game.info.white;

    records_short_name(player[0] ? player : ui_tr(side ? GO_TAG_BLACK
                                                       : GO_TAG_WHITE), name, size);
    if (!rank[0] || UI_SMALL)
        return;
    rb->strlcat(name, " ", size);
    rb->strlcat(name, rank, size);
}

int game_taken(int side)
{
    return board.taken[side ? GO_BLACK_STONE : GO_WHITE_STONE];
}

/* "120 minutes": the file has seconds */
static void write_time(struct text_writer *writer)
{
    int seconds = rb->atoi(game.info.time);
    char text[48];

    if (seconds < 60)
        rb->strlcpy(text, game.info.time, sizeof(text));
    else
        rb->snprintf(text, sizeof(text), ui_plural(GO_MINUTES, seconds / 60),
                     seconds / 60);
    records_write_line(writer, GO_TIME, text, game.info.overtime);
}

void game_write_details(struct text_writer *writer)
{
    const struct sgf_info *info = &game.info;
    char words[96];

    write_result(words, sizeof(words));
    records_write_line(writer, GO_TAG_BLACK, records_known_name(info->black),
                       info->black_rank);
    records_write_line(writer, GO_BLACK_TEAM, info->black_team, "");
    records_write_line(writer, GO_TAG_WHITE, records_known_name(info->white),
                       info->white_rank);
    records_write_line(writer, GO_WHITE_TEAM, info->white_team, "");
    records_write_line(writer, RECORDS_TAG_RESULT,
                       words[0] ? words : info->result, "");
    records_write_line(writer, GO_TAG_NAME, info->game, "");
    records_write_line(writer, RECORDS_TAG_EVENT, info->event, "");
    records_write_line(writer, RECORDS_TAG_ROUND, info->round, "");
    records_write_line(writer, RECORDS_TAG_PLACE, info->place, "");
    records_write_line(writer, LANG_DATE, info->date, "");
    records_write_line(writer, GO_HANDICAP, info->handicap, "");
    records_write_line(writer, GO_KOMI, info->komi, "");
    records_write_line(writer, GO_RULES, info->rules, "");
    write_time(writer);
}

/* ---- Variations ---- */

const char *game_choice(int at)
{
    static char label[8];
    int taken, ways;

    if (game.branch_count == 0)
        return NULL;
    ways = game.is_done ? sgf_variations(&game, at, &taken) : 0;
    if (ways < 2)
        return "";
    rb->snprintf(label, sizeof(label), "%d/%d", taken + 1, ways);
    return label;
}

/* "White Q16", then the comment; or the variation's number */
static void write_way(char *out, int size, int at, int way)
{
    struct sgf_beginning beginning;
    char comment[48];

    out[0] = '\0';
    sgf_describe(&game, at, way, &beginning, comment, sizeof(comment));
    if (beginning.stone != GO_NONE)
        write_player_move(out, size, beginning.stone, beginning.point);
    if (out[0] && comment[0])
        rb->strlcat(out, " ", size);
    rb->strlcat(out, comment, size);
    if (!out[0])
        rb->snprintf(out, size, ui_tr(GO_VARIATION), way + 1);
}

void game_choose(int at)
{
    static char names[WAYS_SHOWN][88];
    const char *options[WAYS_SHOWN];
    int taken, ways = MIN(sgf_variations(&game, at, &taken), WAYS_SHOWN);
    int chosen;

    for (int i = 0; i < ways; i++)
    {
        write_way(names[i], sizeof(names[i]), at, i);
        options[i] = names[i];
    }
    chosen = ui_choose(ui_tr(RECORDS_VARIATIONS), options, ways, taken);
    if (chosen < 0)
        return;
    if (chosen != taken)
        sgf_choose(&game, at, chosen);
    records_go_to(at + 1);
}
