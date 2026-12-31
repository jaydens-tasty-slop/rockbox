/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "options.h"

enum { ROW_REPEAT, ROW_SHUFFLE, SHARED_ROWS };
enum { ID_ROW = 1, MOST_VALUES = 5 };

static struct ui_list list;

static const ui_text_id repeat_names[] = {
    TUNES_CELL_OFF, TUNES_REPEAT_SONG, TUNES_REPEAT_FOLDER,
};
static const ui_text_id on_off[] = { TUNES_CELL_OFF, TUNES_CELL_ON };

static const struct format_option shared_options[SHARED_ROWS] = {
    [ROW_REPEAT] = { TUNES_REPEAT, repeat_names, REPEATS_COUNT },
    [ROW_SHUFFLE] = { TUNES_SHUFFLE, on_off, 2 },
};

static const struct format_option *option_at(int row)
{
    return row < SHARED_ROWS ? &shared_options[row]
                             : &app_format()->options[row - SHARED_ROWS];
}

static uint8_t *value_at(int row)
{
    if (row == ROW_REPEAT)
        return &options.repeat;
    if (row == ROW_SHUFFLE)
        return &options.shuffle;
    return &options.values[row - SHARED_ROWS];
}

static void draw_row(struct rect row, int index, bool focused)
{
    const struct format_option *option = option_at(index);

    (void)focused;
    ui_list_row(row, UI_ICON_NONE, ui_tr(option->name),
                ui_tr(option->values[*value_at(index)]));
}

static void settings_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(LANG_SETTINGS), false);
    ui_key_hint_if_room(&area, ui_tr(UI_CHANGE));
    ui_list(area, &list);
}

static void apply(int row)
{
    if (row == ROW_REPEAT)
        app_apply_repeat();
    else if (row == ROW_SHUFFLE)
        app_apply_shuffle();
    else if (app_format()->apply_options(options.values))
        app_reopen();
}

/* Two values take turns; more are a menu */
static void change(int row)
{
    const struct format_option *option = option_at(row);
    uint8_t *value = value_at(row);
    const char *names[MOST_VALUES];
    int chosen = !*value;

    if (option->count > 2) {
        ui_tr_all(names, option->values, option->count);
        chosen = ui_choose(ui_tr(option->name), names, option->count, *value);
    }
    if (chosen < 0 || chosen == *value)
        return;
    *value = chosen;
    ui_log("%s: %s", ui_tr(option->name), ui_tr(option->values[chosen]));
    apply(row);
}

static bool settings_event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (event->type != UI_ACTIVATE || event->target < ID_ROW)
        return false;
    change(event->target - ID_ROW);
    return true;
}

static void settings_enter(void)
{
    list = (struct ui_list){
        .count = SHARED_ROWS + app_format()->option_count,
        .draw_row = draw_row, .first_id = ID_ROW,
    };
}

const struct ui_screen settings_screen = {
    .name = "settings", .enter = settings_enter, .draw = settings_draw,
    .event = settings_event,
};
