/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One entry. Its password shows on request, and then the display stays on for
 * two minutes at most. */
#include "keybox.h"
#include "field.h"

#define SHOWN_FOR (120 * HZ)

enum { ID_SHOW = 1, ID_EDIT, ID_DELETE };

static const struct ui_screen hidden_screen, shown_screen;
static int shown_entry;
static long last_use;

static bool password_shows(void)
{
    return ui_current() == &shown_screen;
}

const char *entry_name(int index)
{
    const char *title = vault.of[index].title;

    return ui_is_blank(title) ? ui_tr(KEYBOX_NO_TITLE) : title;
}

/* ---- drawing ---- */

static void draw_label(struct rect *area, const char *label)
{
    ui_text(rect_cut_top(area, ui_metrics.text), label, ui_colors.text_dim,
            UI_LEFT);
}

static void draw_value(struct rect *area, const char *text)
{
    int height = MAX(draw_long_text(*area, text, ui_colors.text),
                     ui_metrics.text);

    rect_cut_top(area, height + ui_metrics.gap);
}

static void draw_password(struct rect *area)
{
    if (password_shows())
        draw_value(area, vault.of[shown_entry].password);
    else {
        if (!ui_is_read())
            draw_dots(rect_cut_top(area, ui_metrics.text),
                      HIDDEN_DOTS, ui_colors.text);
        rect_cut_top(area, ui_metrics.gap);
    }
}

static void draw_show_button(struct rect r)
{
    if (password_shows())
        draw_button(r, ui_tr(KEYBOX_HIDE_PASSWORD), ui_tr(KEYBOX_HIDE),
                    UI_PRIMARY, ID_SHOW);
    else
        draw_button(r, ui_tr(KEYBOX_SHOW_PASSWORD), ui_tr(KEYBOX_SHOW),
                    UI_PRIMARY, ID_SHOW);
}

static void draw(void)
{
    const struct vault_entry *entry = &vault.of[shown_entry];
    struct rect area = ui_screen_area(), row;

    ui_header(&area, entry_name(shown_entry), true);
    row = ui_cut_button_row(&area);
    ui_buttons_in(row,
        (struct ui_choice){ ui_tr(LANG_EDIT), UI_SECONDARY, ID_EDIT },
        (struct ui_choice){ ui_tr(LANG_DELETE), UI_NEGATIVE, ID_DELETE });
    if (entry->password[0])
        draw_show_button(ui_cut_button_row(&area));

    rect_cut_top(&area, ui_metrics.gap / 2);
    draw_label(&area, ui_tr(KEYBOX_USER_NAME));
    draw_value(&area, entry->user[0] ? entry->user : ui_tr(KEYBOX_NOTHING));
    draw_label(&area, ui_tr(KEYBOX_PASSWORD));
    if (entry->password[0])
        draw_password(&area);
    else
        draw_value(&area, ui_tr(KEYBOX_NOTHING));
}

/* ---- events ---- */

static void show(bool yes)
{
    last_use = *rb->current_tick;
    ui_replace(yes ? &shown_screen : &hidden_screen);
    ui_set_focus(ID_SHOW);
}

static void tick(void)
{
    if (TIME_AFTER(*rb->current_tick, last_use + SHOWN_FOR))
        show(false);
}

static void remove_it(void)
{
    if (!may_save() ||
        !ui_confirm_name(ui_tr(KEYBOX_DELETE_ASK), entry_name(shown_entry)))
        return;
    if (is_done(vault_remove(shown_entry)))
        ui_pop();
}

static bool event(const struct ui_event *event)
{
    last_use = *rb->current_tick;
    if (plain_menu_event(event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_SHOW)
        show(!password_shows());
    else if (event->target == ID_DELETE)
        remove_it();
    else if (may_change()) {
        show(false);
        edit_open(shown_entry);
    }
    return true;
}

static const struct ui_screen hidden_screen = {
    .name = "entry", .draw = draw, .event = event,
};

static const struct ui_screen shown_screen = {
    .name = "password shown", .draw = draw, .event = event,
    .tick = tick, .tick_hz = 1, .keep_awake = true,
};

void entry_open(int index)
{
    shown_entry = index;
    ui_push(&hidden_screen);
    ui_set_focus(ID_SHOW);
}
