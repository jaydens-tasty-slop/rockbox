/* SPDX-License-Identifier: GPL-2.0-or-later */
/* To a game by its number: a long list takes long to scroll */
#include "records.h"

enum { ID_OPEN = 1 };

#define RULER_MARKS     200     /* at most, from the first game to the last */

static struct ui_ruler number = { .min = 0, .step = 1 };
static struct records_row row;

static void read_row(void)
{
    records_app->read_row(records_app->index->starts[number.value - 1],
                          &row);
}

static void go_to_enter(void)
{
    number.min = 1;
    number.max = records_app->index->count;
    number.mark = 1 + records_app->index->count / RULER_MARKS;
    number.pixels = UI_SMALL ? 5 : 8;
    ui_ruler_move(&number, 1 + records_list_selected());
    read_row();
}

static void go_to_draw(void)
{
    struct rect area = ui_screen_area(), grip;
    char digits[12], players[96];

    ui_header(&area, ui_tr(RECORDS_GO_TO_GAME), false);
    ui_key_hint(&area, ui_tr(UI_OPEN), NULL);
    if (UI_TOUCH)
        ui_button(ui_cut_buttons(&area), ui_tr(UI_OPEN),
                  UI_PRIMARY, ID_OPEN);
    rect_cut_bottom(&area, ui_metrics.gap);
    grip = area;
    ui_ruler(rect_cut_bottom(&area, 2 * ui_metrics.text + ui_metrics.gap),
             grip, &number);
    records_write_players(players, sizeof(players), &row, number.value);
    ui_text(rect_cut_bottom(&area, 2 * ui_metrics.text), players,
            ui_colors.text_dim, UI_CENTER);
    rb->snprintf(digits, sizeof(digits), "%d", number.value);
    ui_digits(rect_centered(area, area.w, MIN(area.h, area.w / 4)), digits,
              ui_colors.text, UI_CENTER);
}

/* Further with each press while a key is held */
static void step(const struct ui_event *event, int direction)
{
    int size = event->repeat < 10 ? 1 : event->repeat < 25 ? 10 : 100;

    ui_ruler_move(&number, number.value + direction * MIN(size, number.mark * 10));
}

static bool go_to_event(const struct ui_event *event)
{
    /* the other of Left and Right is left to go back */
    if (event->type == UI_KEY_UP || event->type == ui_onward_key())
        step(event, 1);
    else if (event->type == UI_KEY_DOWN)
        step(event, -1);
    else if (event->type == UI_KEY_SELECT || event->type == UI_ACTIVATE)
    {
        records_list_select(number.value - 1);
        records_game_open(number.value - 1);
        ui_replace(&records_game_screen);
        return true;
    }
    else if (!ui_ruler_event(&number, event))
        return false;
    read_row();
    return true;
}

const struct ui_screen records_go_to_screen = {
    .name = "go to", .enter = go_to_enter, .draw = go_to_draw,
    .event = go_to_event,
};
