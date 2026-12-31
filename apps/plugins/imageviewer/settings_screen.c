/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "viewer_screens.h"
#include "viewer_settings.h"

enum { ROW_SECONDS, ROW_CAPTIONS, ROW_COUNT };
enum { ID_ROWS = 1 };

#define SECONDS_SIZE 12                 /* "60 s" */


static void row_draw(struct rect r, int index, bool focused)
{
    static const ui_text_id labels[ROW_COUNT] = {
        IMAGEVIEWER_SLIDESHOW, IMAGEVIEWER_CAPTIONS };
    char seconds[SECONDS_SIZE];
    const char *const values[ROW_COUNT] = {
        seconds, ui_tr(viewer_settings.captions ? LANG_ON : LANG_OFF) };

    (void)focused;
    rb->snprintf(seconds, sizeof(seconds), ui_tr(IMAGEVIEWER_SECONDS),
                 viewer_settings.slideshow_seconds);
    ui_list_row(r, UI_ICON_NONE, ui_tr(labels[index]), values[index]);
}

static struct ui_list list = {
    .count = ROW_COUNT, .draw_row = row_draw, .first_id = ID_ROWS };

static void settings_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(LANG_SETTINGS), false);
    ui_key_hint_if_room(&area, ui_tr(UI_CHANGE));
    ui_list(area, &list);
}

static void choose_seconds(void)
{
    static const int seconds[] = { 2, 3, 5, 10, 20, 60 };
    char texts[ARRAYLEN(seconds)][SECONDS_SIZE];
    const char *names[ARRAYLEN(seconds)];
    int selected = 0;

    for (int i = 0; i < (int)ARRAYLEN(seconds); i++)
    {
        rb->snprintf(texts[i], sizeof(texts[i]), ui_tr(IMAGEVIEWER_SECONDS), seconds[i]);
        names[i] = texts[i];
        if (seconds[i] <= viewer_settings.slideshow_seconds)
            selected = i;
    }
    int chosen = ui_choose(ui_tr(IMAGEVIEWER_EACH_PICTURE_FOR), names, ARRAYLEN(seconds),
                           selected);
    if (chosen >= 0)
        viewer_settings.slideshow_seconds = seconds[chosen];
}

static void change_row(int row)
{
    switch (row)
    {
    case ROW_SECONDS:
        choose_seconds();
        break;
    case ROW_CAPTIONS:
        viewer_settings.captions = !viewer_settings.captions;
        break;
    }
}

static bool settings_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    change_row(event->target - ID_ROWS);
    return true;
}

const struct ui_screen settings_screen = {
    .name = "settings", .draw = settings_draw, .event = settings_event };
