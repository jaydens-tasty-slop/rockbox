/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The titles of all entries */
#include "keybox.h"

enum { ID_ADD = 1, ID_ROWS = 100 };

static void draw_row(struct rect r, int index, bool focused)
{
    (void)focused;
    ui_list_row(r, UI_ICON_NONE, entry_name(index), NULL);
}

static struct ui_list list = { .draw_row = draw_row, .first_id = ID_ROWS };

/* What is wrong with the file, or NULL */
static const char *notice(void)
{
    if (vault.is_read_only)
        return ui_tr(UI_SMALL ? KEYBOX_READ_ONLY_SHORT
                              : KEYBOX_READ_ONLY_LIST);
    if (vault.is_cut_off)
        return ui_tr(UI_SMALL ? KEYBOX_CUT_OFF_SHORT : KEYBOX_CUT_OFF);
    return NULL;
}

static void draw_notice(struct rect *area)
{
    const char *text = notice();

    if (!text)
        return;
    ui_text_wrapped(rect_cut_top(area, ui_text_wrapped_height(area->w, text)),
                    text, ui_colors.negative, UI_LEFT);
    rect_cut_top(area, ui_metrics.gap);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    if (!vault.is_open)                 /* the next poll locks */
        return;
    ui_header(&area, "Keybox", true);
    ui_button(ui_cut_button_row(&area), ui_tr(LANG_ADD), UI_PRIMARY, ID_ADD);
    draw_notice(&area);
    list.count = vault.count;
    if (vault.count > 0)
        ui_list(area, &list);
    else
        ui_message(area, UI_SMALL ? UI_ICON_NONE : UI_ICON_LOCK,
                   ui_tr(KEYBOX_EMPTY), ui_tr(KEYBOX_ADD_FIRST));
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(KEYBOX_CHANGE_MASTER), ui_tr(KEYBOX_LOCK), ui_tr(KEYBOX_RESET),
    };

    switch (keybox_menu(entries, ARRAYLEN(entries))) {
    case 0:
        if (may_save())
            password_open_change();
        break;
    case 1:
        lock_now();
        break;
    case 2:
        ask_reset();
        break;
    }
}

static void add(void)
{
    if (vault.count >= MOST_TO_ADD)
        ui_toast(ui_tr(KEYBOX_FULL));
    else
        edit_open_new();
}

static void enter(void)
{
    list.selected = ui_clamp(list.selected, 0, MAX(vault.count - 1, 0));
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (event->type == UI_KEY_MENU)
        open_menu();
    else if (event->type == UI_ACTIVATE && event->target == ID_ADD)
        add();
    else if (event->type == UI_ACTIVATE)
        entry_open(event->target - ID_ROWS);
    else
        return false;
    return true;
}

const struct ui_screen list_screen = {
    .name = "list", .enter = enter, .draw = draw, .event = event,
};
