/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first screen when there is no list to open: none yet, or its file is
 * damaged or can't be read. */
#include "keybox.h"
#include "field.h"

enum { ID_MAIN = 1, ID_BACK };

static enum vault_file file;

static const struct {
    enum ui_icon icon;
    ui_text_id title, detail, button, short_button;
} views[] = {
    [FILE_NONE] = { UI_ICON_LOCK, KEYBOX_START,
                    UI_SMALL ? KEYBOX_ONE_OPENS_ALL_SHORT
                             : KEYBOX_ONE_OPENS_ALL,
                    KEYBOX_CHOOSE_PASSWORD, KEYBOX_CHOOSE },
    [FILE_TOO_SHORT] = { UI_ICON_FILE, KEYBOX_FILE_DAMAGED,
                         KEYBOX_NOTHING_READ, KEYBOX_RESET_BUTTON,
                         KEYBOX_RESET_BUTTON },
    [FILE_UNREADABLE] = { UI_ICON_FILE, KEYBOX_CARD_FAULT,
                          KEYBOX_LIST_UNREADABLE, KEYBOX_TRY_AGAIN,
                          KEYBOX_AGAIN },
};

static void enter(void)
{
    file = vault_look();
}

static void draw(void)
{
    struct rect area = ui_screen_area(), row;

    if (file == FILE_LOCKED)            /* another screen comes */
        return;
    ui_header(&area, "Keybox", true);
    row = ui_cut_button_row(&area);
    if (file != FILE_NONE)
        ui_button(rect_cut_right(&row, row.w / 2), ui_tr(LANG_BACK),
                  UI_SECONDARY, ID_BACK);
    if (file != FILE_NONE)
        rect_cut_right(&row, ui_metrics.gap);
    draw_button(row, ui_tr(views[file].button), ui_tr(views[file].short_button),
                file == FILE_TOO_SHORT ? UI_NEGATIVE : UI_PRIMARY, ID_MAIN);
    ui_message(area, UI_SMALL ? UI_ICON_NONE : views[file].icon,
               ui_tr(views[file].title), ui_tr(views[file].detail));
}

static void act(void)
{
    if (file == FILE_NONE)
        password_open_new();
    else if (file == FILE_TOO_SHORT)
        ask_reset();
    else
        show_at_bottom(screen_for_file());
}

static bool event(const struct ui_event *event)
{
    if (plain_menu_event(event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_BACK)
        ui_quit();
    else
        act();
    return true;
}

const struct ui_screen start_screen = {
    .name = "start", .enter = enter, .draw = draw, .event = event,
};
