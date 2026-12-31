/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Chess Games: reads the games of a .pgn file and steps through them. The
 * screens are game_records/'s. */
#include "chess_games.h"
#include "pgn.h"
#include "../bluetooth/chess/chess_save.h"
#include "plugintexts/game_records_english.h"

/* Of the Chessbox before bluetooth/chess (chessbox_pgn.c) */
#define CHESSBOX_FILE   PLUGIN_GAMES_DATA_DIR "/chessbox.pgn"

#define TOKENS_A_STEP   50

static struct pgn_index games;

static void index_start(uint32_t *starts, int room)
{
    pgn_index_start(&games, &records_text, starts, room);
}

static void index_step(void)
{
    pgn_index_step(&games, TOKENS_A_STEP);
}

static void read_row(uint32_t start, struct records_row *row)
{
    static const char *const results[] = {
        [PGN_UNKNOWN] = "", [PGN_WHITE_WON] = "1-0",
        [PGN_BLACK_WON] = "0-1", [PGN_DRAW] = "1/2",
    };
    struct pgn_tags tags;

    rb->memset(row, 0, sizeof(*row));
    pgn_read_tags(&records_text, start, &tags);
    records_short_name(tags.white, row->first, sizeof(row->first));
    records_short_name(tags.black, row->second, sizeof(row->second));
    rb->strlcpy(row->year, tags.date, sizeof(row->year));
    rb->strlcpy(row->occasion, tags.event[0] ? tags.event : tags.site,
                sizeof(row->occasion));
    rb->strlcpy(row->result, results[tags.result], sizeof(row->result));
}

static void turn_board(void)
{
    game_board.turned = !game_board.turned;
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct records_entry entries[] = {
        { CHESS_TURN_BOARD, turn_board },
    };
    static const struct records_own_file own_files[] = {
        { RECORDS_MY_GAMES, CHESS_SAVE_FILE },
        { CHESS_OLD_GAMES, CHESSBOX_FILE },
    };
    static const struct records_app app = {
        .own_files = own_files, .own_count = ARRAYLEN(own_files),
        .name = "chess games", .ending = ".pgn", .has_notation = true,
        .index = &games.list, .index_start = index_start,
        .index_step = index_step, .read_row = read_row,
        .game_start = game_start, .game_step = game_step,
        .is_read = game_is_read, .last_position = game_plies,
        .set_position = game_set_ply, .write_texts = game_write_texts,
        .read_comment = game_read_comment,
        .has_long_texts = game_has_long_texts,
        .write_details = game_write_details, .read_name = game_read_name,
        .board = &game_board, .place_look = game_square_look,
        .draw_board = game_draw_board, .name_colors = game_name_colors,
        .entries = entries, .entry_count = ARRAYLEN(entries),
    };

    return records_run(&app, parameter);
}
