/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The folder to look in: the folders in one, to go down into, and a button
 * for the one that shows. */
#include "find_app.h"
#include "folder_names.h"

enum { ID_USE = 1, ID_ROWS };

static char path[MAX_PATH];

static bool is_root(void)
{
    return path[1] == '\0';
}

/* Before the folders comes the way up */
static int first_folder_row(void)
{
    return is_root() ? 0 : 1;
}

static void draw_folder(struct rect r, int index, bool focused)
{
    int folder = index - first_folder_row();

    (void)focused;
    if (folder < 0)
        ui_list_row(r, UI_ICON_UP, ui_tr(FILES_UP), NULL);
    else
        ui_list_row(r, UI_ICON_FOLDER, folder_names_get(folder), NULL);
}

static struct ui_list list;

static void show_from_the_top(void)
{
    list = (struct ui_list){ .draw_row = draw_folder, .first_id = ID_ROWS };
    ui_set_focus(ID_USE);
}

static void go_to(const char *folder)
{
    if (!folder_names_open(folder)) {
        ui_toast(ui_tr(FILES_FOLDER_UNREADABLE));
        return;
    }
    rb->strlcpy(path, folder, sizeof(path));
    show_from_the_top();
}

static void go_up(void)
{
    char folder[MAX_PATH];

    path_folder(folder, path);
    go_to(folder);
}

static void go_down(int index)
{
    char folder[MAX_PATH];

    rb->strcpy(folder, path);
    if (path_add(folder, folder_names_get(index)))
        go_to(folder);
}

static void pick_enter(void)
{
    rb->strcpy(path, "/");
    go_to("/");
    go_to(search.place);
}

static void pick_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, is_root() ? ui_tr(FILES_THE_CARD) : path_name(path),
              true);
    ui_key_hint_if_room(&area, ui_tr(FILES_CHOOSE));
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    ui_button(ui_cut_buttons(&area),
              ui_tr(FILES_LOOK_IN_HERE), UI_PRIMARY, ID_USE);
    rect_cut_bottom(&area, ui_metrics.gap);
    list.count = first_folder_row() + folder_names_count();
    if (list.count > 0)
        ui_list(area, &list);
    else
        ui_message(area, UI_ICON_FOLDER, ui_tr(FILES_NO_FOLDERS), NULL);
}

static bool pick_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return app_menu_event(event) || ui_list_event(&list, event);

    int folder = event->target - ID_ROWS - first_folder_row();
    if (event->target == ID_USE) {
        rb->strcpy(search.place, path);
        ui_pop();
    } else if (folder < 0)
        go_up();
    else
        go_down(folder);
    return true;
}

const struct ui_screen pick_folder_screen = {
    .name = "pick folder", .enter = pick_enter, .draw = pick_draw,
    .event = pick_event,
};
