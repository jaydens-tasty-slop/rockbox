/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An entry's three texts. Nothing is saved before Save. */
#include "keybox.h"
#include "field.h"

#define NEW_ENTRY (-1)

enum { ID_SAVE = 1, ID_ROWS = 100 };
enum { ROW_TITLE, ROW_USER, ROW_PASSWORD, ROW_COUNT };

static int edited;                      /* or NEW_ENTRY */
static struct vault_entry draft, before;

void edit_forget(void)
{
    wipe(&draft, sizeof(draft));
    wipe(&before, sizeof(before));
}

bool edit_has_changes(void)
{
    return rb->strcmp(draft.title, before.title) ||
           rb->strcmp(draft.user, before.user) ||
           rb->strcmp(draft.password, before.password);
}

/* ---- drawing ---- */

static char *text_of(int row)
{
    char *const texts[ROW_COUNT] = { draft.title, draft.user,
                                     draft.password };

    return texts[row];
}

static void draw_password_row(struct rect r, const char *label)
{
    ui_text(rect_cut_left(&r, ui_text_width(label) + ui_metrics.gap), label,
            ui_colors.text, UI_LEFT);
    if (!ui_is_read())
        draw_dots(rect_cut_right(&r, HIDDEN_DOTS * ui_metrics.text / 2),
                  HIDDEN_DOTS, ui_colors.text_dim);
}

static void draw_row(struct rect r, int index, bool focused)
{
    static const ui_text_id labels[ROW_COUNT] = {
        LANG_ID3_TITLE, UI_SMALL ? KEYBOX_USER_NAME_SHORT : KEYBOX_USER_NAME,
        KEYBOX_PASSWORD,
    };
    const char *label = ui_tr(labels[index]);
    const char *text = text_of(index);

    (void)focused;
    if (index == ROW_PASSWORD && text[0])
        draw_password_row(r, label);
    else
        ui_list_row(r, UI_ICON_NONE, label,
                    ui_is_blank(text) ? ui_tr(KEYBOX_NOTHING) : text);
}

static struct ui_list list = {
    .count = ROW_COUNT, .draw_row = draw_row, .first_id = ID_ROWS,
};

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(edited == NEW_ENTRY ? KEYBOX_NEW_ENTRY : LANG_EDIT),
              true);
    ui_button(ui_cut_button_row(&area), ui_tr(LANG_SAVE), UI_PRIMARY, ID_SAVE);
    ui_list(area, &list);
}

/* ---- events ---- */

static void type_text(int row)
{
    char text[FIELD_SIZE];

    rb->strlcpy(text, text_of(row), sizeof(text));
    if (type_in_rockbox(text, sizeof(text)))
        rb->strlcpy(text_of(row), text, sizeof(text));
    wipe(text, sizeof(text));
}

static void save(void)
{
    /* the old Keybox let some be saved without */
    if (edited == NEW_ENTRY && ui_is_blank(draft.title)) {
        ui_toast(ui_tr(KEYBOX_GIVE_TITLE));
        return;
    }
    if (edit_has_changes()) {
        if (!may_save() ||
            !is_done(edited == NEW_ENTRY ? vault_add(&draft)
                                         : vault_replace(edited, &draft)))
            return;
    }
    edit_forget();
    ui_pop();
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event) || plain_menu_event(event))
        return true;
    if (event->type == UI_KEY_BACK) {
        if (edit_has_changes() && !ui_confirm(ui_tr(KEYBOX_DISCARD_ASK)))
            return true;
        edit_forget();
        return false;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_SAVE)
        save();
    else
        type_text(event->target - ID_ROWS);
    return true;
}

static void open_editor(int index)
{
    static const struct ui_screen edit_screen = {
        .name = "edit", .draw = draw, .event = event,
    };

    edited = index;
    before = draft;
    list.selected = 0;
    list.area.h = 0;                    /* from its top */
    ui_push(&edit_screen);
}

void edit_open(int index)
{
    draft = vault.of[index];
    open_editor(index);
}

void edit_open_new(void)
{
    edit_forget();
    if (may_change())
        open_editor(NEW_ENTRY);
}
