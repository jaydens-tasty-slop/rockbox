/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The games of the file. It can be used while the file is still read. */
#include "records.h"

enum { ID_ROWS = 1 };

#define KEPT_ROWS       16      /* more than are in view */

/* Rows are read from the card while drawing; this keeps the ones in view */
static struct kept
{
    int number;                 /* the game's, from 1; 0: empty */
    struct records_row row;
} kept[KEPT_ROWS];

static void draw_row(struct rect r, int index, bool focused);
static struct ui_list list = { .draw_row = draw_row, .first_id = ID_ROWS };
static bool one_game_opened;    /* a file with one game has no use for a list */

void records_list_reset(void)
{
    list = (struct ui_list) { .draw_row = draw_row, .first_id = ID_ROWS };
    rb->memset(kept, 0, sizeof(kept));
    one_game_opened = false;
}

void records_list_select(int index)
{
    list.selected = index;
}

int records_list_selected(void)
{
    return list.selected;
}

static void list_enter(void)
{
    ui_list_show(&list, list.selected);
    ui_set_focus(ID_ROWS + list.selected);
}

/* ---- Rows ---- */

static const struct records_row *get_row(int index)
{
    struct kept *place = &kept[index % KEPT_ROWS];

    if (place->number != index + 1)
        records_app->read_row(records_app->index->starts[index],
                              &place->row);
    place->number = index + 1;
    return &place->row;
}

/* What a last row says when not all of the file is in the list; or NULL */
static const char *notice(void)
{
    const struct text_index *games = records_app->index;
    static char text[96];

    if (records_text.failed && games->is_done)
        return ui_tr(RECORDS_REST_UNREAD);
    if (!games->is_full)
        return NULL;
    rb->snprintf(text, sizeof(text),
                 ui_plural(RECORDS_FIRST_GAMES, games->count), games->count);
    return text;
}

void records_write_players(char *out, int size, const struct records_row *row,
                           int number)
{
    if (row->first[0] || row->second[0])
        rb->snprintf(out, size, "%s - %s", records_known_name(row->first),
                     records_known_name(row->second));
    else if (row->name[0])
        rb->strlcpy(out, row->name, size);
    else
        rb->snprintf(out, size, ui_tr(RECORDS_GAME_NUMBER), number);
}

/* Its words are made at each draw, as those of every screen */
static void draw_game(struct rect r, int index)
{
    const struct records_row *row = get_row(index);
    struct rect lines = rect_centered(r, r.w, 2 * ui_metrics.text);
    char players[96], details[128];

    records_write_players(players, sizeof(players), row, index + 1);
    records_write_parts(details, sizeof(details), row->year,
                        row->remark ? ui_tr(row->remark) : row->occasion);
    ui_list_row(rect_cut_top(&lines, ui_metrics.text), UI_ICON_NONE,
                players, row->result[0] ? row->result : NULL);
    ui_text(lines, details, ui_colors.text_dim, UI_LEFT);
}

static void draw_row(struct rect r, int index, bool focused)
{

    (void)focused;
    if (index >= records_app->index->count)
    {
        ui_text_wrapped(r, notice() ? notice() : "", ui_colors.text_dim,
                        UI_LEFT);
        return;
    }
    draw_game(r, index);
}

/* ---- Drawing ---- */

static void list_draw(void)
{
    const struct text_index *games = records_app->index;
    struct rect area = ui_screen_area();
    char title[64];

    if (games->is_done)
        ui_header(&area, records_file_name(), true);
    else
    {
        rb->snprintf(title, sizeof(title),
                     ui_plural(RECORDS_READING_GAMES, games->count),
                     games->count);
        ui_header(&area, title, true);
    }
    if (games->is_done && !games->count)
    {
        ui_message(area, UI_SMALL ? UI_ICON_NONE : UI_ICON_FILE,
                   ui_tr(records_text.failed ? RECORDS_FILE_UNREAD
                                             : RECORDS_NO_GAMES), NULL);
        return;
    }
    ui_key_hint(&area, ui_tr(UI_OPEN), NULL);
    list.row_height = MAX(2 * ui_metrics.text + ui_metrics.gap,
                          ui_metrics.target);
    ui_list(area, &list);
}

/* ---- Reading on ---- */

static void open_game(int index)
{
    list.selected = index;
    records_game_open(index);
    ui_push(&records_game_screen);
}

static void list_tick(void)
{
    const struct text_index *games = records_app->index;
    long start = *rb->current_tick;
    int before = games->count;
    bool rows_missing = before * list.row_height < list.area.h;

    if (games->is_done)
    {
        ui_set_tick_rate(0);
        return;
    }
    while (!games->is_done && !records_time_is_up(start))
        records_app->index_step();
    list.count = games->count + (notice() ? 1 : 0);
    if (games->is_done || rows_missing)
        ui_redraw();
    else if (games->count != before)
        ui_redraw_rect((struct rect) { 0, 0, LCD_WIDTH, ui_metrics.header });
    if (games->is_done)
        ui_log("%d games, full %d", games->count, games->is_full);
    if (games->is_done && games->count == 1 && !one_game_opened)
    {
        one_game_opened = true;
        records_game_open(0);
        ui_replace(&records_game_screen);
    }
}

/* ---- Events ---- */

static void open_menu(void)
{
    const char *entries[2 + RECORDS_OWN_MAX] = {
        ui_tr(RECORDS_GO_TO_GAME), ui_tr(RECORDS_ANOTHER_FILE)
    };
    int skipped = records_app->index->count > 1 ? 0 : 1;
    int count = records_add_own(entries, 2);
    int choice = records_menu(entries + skipped, count - skipped);

    if (choice < 0)
        return;
    choice += skipped;
    if (choice == 0)
        ui_push(&records_go_to_screen);
    else if (choice == 1)
        records_choose_file();
    else
        records_open_own(choice - 2);
}

static bool list_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU)
    {
        open_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    if (event->target - ID_ROWS < records_app->index->count)
        open_game(event->target - ID_ROWS);
    return true;
}

const struct ui_screen records_list_screen = {
    .name = "list", .enter = list_enter, .draw = list_draw,
    .event = list_event, .tick = list_tick, .tick_hz = RECORDS_WORK_HZ,
};
