/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The songs of the folder, to go straight to one. */
#include "app.h"
#include "folder.h"

enum { ID_ROW = 1 };

static struct ui_list list;

static void draw_row(struct rect row, int index, bool focused)
{
    (void)focused;
    ui_list_row(row, index == folder_present() ? UI_ICON_PLAY : UI_ICON_NOTE,
                folder_name(index), NULL);
}

static void files_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_line_that_fits(area.w, ui_tr(TUNES_SONGS), ui_tr(TUNES_SONGS_SHORT)),
              false);
    ui_key_hint_if_room(&area, ui_tr(LANG_PLAY));
    if (list.count)
        ui_list(area, &list);
    else
        ui_message(area, UI_ICON_FOLDER, ui_tr(TUNES_NO_SONG_YET), NULL);
}

static bool files_event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (event->type != UI_ACTIVATE || event->target < ID_ROW)
        return false;
    ui_pop();
    app_open(event->target - ID_ROW);
    return true;
}

static void files_enter(void)
{
    list = (struct ui_list){
        .count = folder_count(), .draw_row = draw_row, .first_id = ID_ROW,
        .selected = folder_count() ? folder_present() : 0,
    };
}

const struct ui_screen files_screen = {
    .name = "files", .enter = files_enter, .draw = files_draw,
    .event = files_event,
};
