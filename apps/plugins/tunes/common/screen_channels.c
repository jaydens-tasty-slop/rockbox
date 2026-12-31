/* SPDX-License-Identifier: GPL-2.0-or-later */
/* All channels with their full names, to silence some. */
#include "app.h"
#include "player.h"
#include "strip.h"

enum { ID_ALL = 1, ID_ROW = 100 };

static struct ui_list list;

static void draw_row(struct rect row, int channel, bool focused)
{
    char name[48];
    int size = ui_metrics.text * 2 / 3;
    struct rect mark = rect_cut_left(&row, size);

    (void)focused;
    ui_fill_round(rect_centered(mark, size, size), 3, channel_color(channel));
    rect_cut_left(&row, ui_metrics.gap);
    app_format()->channel_detail(channel, name, sizeof(name));
    ui_list_row(row, UI_ICON_NONE, name,
                ui_tr(player_is_muted(channel) ? TUNES_CELL_OFF
                                               : TUNES_CELL_ON));
}

static void channels_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(LANG_CHANNELS), false);
    ui_key_hint(&area, ui_tr(TUNES_ON_OR_OFF), ui_tr(TUNES_ONLY_THIS));
    if (player_any_muted())
        ui_button(ui_cut_buttons(&area),
                  ui_tr(TUNES_ALL_ON), UI_SECONDARY, ID_ALL);
    if (list.count)
        ui_list(area, &list);
    else
        ui_message(area, UI_ICON_NOTE, ui_tr(TUNES_NO_SONG_YET), NULL);
}

static void all_on(void)
{
    for (int i = 0; i < list.count; i++)
        if (player_is_muted(i))
            player_toggle_mute(i);
    ui_set_focus(ID_ROW + list.selected);
}

static bool channels_event(const struct ui_event *event)
{
    bool is_onward = event->type == ui_onward_key();
    int target = is_onward ? ui_focus() : event->target;

    if (ui_list_event(&list, event))
        return true;
    if (event->type == UI_ACTIVATE && target == ID_ALL)
        all_on();
    else if (target < ID_ROW || event->repeat)
        return false;
    else if (event->type == UI_ACTIVATE)
        player_toggle_mute(target - ID_ROW);
    else if (event->type == UI_ACTIVATE_LONG || is_onward)
        player_toggle_solo(target - ID_ROW);
    else
        return false;
    return true;
}

static void channels_enter(void)
{
    list = (struct ui_list){
        .count = player_song()->channels, .draw_row = draw_row,
        .first_id = ID_ROW,
    };
}

const struct ui_screen channels_screen = {
    .name = "channels", .enter = channels_enter, .draw = channels_draw,
    .event = channels_event,
};
