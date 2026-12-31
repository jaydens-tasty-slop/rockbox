/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Go Games: reads the games of an .sgf file and steps through them. The
 * screens are game_records/'s. */
#include "go_games.h"
#include "../bluetooth/go/go_save.h"
#include "plugintexts/game_records_english.h"

#define TOKENS_A_STEP   50

static struct sgf_index games;

static void index_start(uint32_t *starts, int room)
{
    sgf_index_start(&games, &records_text, starts, room);
}

static void index_step(void)
{
    sgf_index_step(&games, TOKENS_A_STEP);
}

static void read_row(uint32_t start, struct records_row *row)
{
    static struct sgf_info info;        /* big for a stack */

    rb->memset(row, 0, sizeof(*row));
    sgf_read_info(&records_text, start, &info);
    records_short_name(info.black, row->first, sizeof(row->first));
    records_short_name(info.white, row->second, sizeof(row->second));
    rb->strlcpy(row->name, info.game, sizeof(row->name));
    rb->strlcpy(row->year, info.date, sizeof(row->year));
    rb->strlcpy(row->occasion, info.event[0] ? info.event : info.place,
                sizeof(row->occasion));
    rb->strlcpy(row->result, info.result, sizeof(row->result));
    if (!info.is_go)
        row->remark = GO_NOT_GO;
}

static struct records_entry entries[1];

static void zoom(void)
{
    board_zoom();
    entries[0].name = board_zoom_text();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct records_own_file own_files[] = {
        { RECORDS_MY_GAMES, GO_SAVE_FILE },
    };
    static const struct records_app app = {
        .own_files = own_files, .own_count = ARRAYLEN(own_files),
        .name = "go games", .ending = ".sgf",
        .index = &games.list, .index_start = index_start,
        .index_step = index_step, .read_row = read_row,
        .game_start = game_start, .game_step = game_step,
        .is_read = game_is_read, .last_position = game_last_node,
        .set_position = game_set_node, .write_texts = game_write_texts,
        .read_comment = game_read_comment,
        .has_long_texts = game_has_long_texts,
        .write_details = game_write_details, .read_name = game_read_name,
        .dark_begins = true, .taken = game_taken,
        .board = &board_view, .place_look = board_look,
        .draw_board = board_draw, .name_colors = board_name_colors,
        .choice = game_choice, .choose = game_choose,
        .entries = entries, .entry_count = ARRAYLEN(entries),
    };

    entries[0] = (struct records_entry) { board_zoom_text(), zoom };
    return records_run(&app, parameter);
}
