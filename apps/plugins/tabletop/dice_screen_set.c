/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which dice there are: those of the set at the top, to take away, and all
 * kinds under them, to add. The set on the tray follows at once. */
#include "dice.h"
#include "dice_draw.h"
#include "dice_state.h"
#include "dice_tray.h"

enum { ID_ROLL = 1, ID_LESS, ID_MORE, ID_CLEAR, ID_SAVE, ID_KINDS = 20,
       ID_DICE = 100 };

#define KIND_COLUMNS 4

/* May be empty for a while, which the tray never is */
static struct dice_set edited;

/* ---- drawing ---- */

/* With keys the bottom row says what Select does: a small screen has no room
 * for names beside the dice */
static void write_hint(char *hint, size_t size, int focus)
{
    if (focus == ID_LESS || focus == ID_MORE)
        rb->strlcpy(hint, ui_tr(focus == ID_LESS ? TABLETOP_SUM_LESS
                                                  : TABLETOP_SUM_MORE), size);
    else if (focus == ID_CLEAR)
        rb->strlcpy(hint, ui_tr(TABLETOP_REMOVE_ALL), size);
    else if (focus >= ID_DICE)
        rb->snprintf(hint, size, ui_tr(TABLETOP_REMOVE_DIE),
                     die_sides[set_die_kind(&edited, focus - ID_DICE)]);
    else if (focus >= ID_KINDS)
        rb->snprintf(hint, size, ui_tr(TABLETOP_ADD_DIE),
                     die_sides[focus - ID_KINDS]);
    else
        rb->strlcpy(hint, ui_tr(TABLETOP_ROLL), size);
}

static void draw_hint(struct rect *area)
{
    char hint[48];

    write_hint(hint, sizeof(hint), ui_focus());
    ui_name(ui_focus(), hint);          /* the dice are pictures */
    ui_key_hint(area, hint, NULL);
}

static void draw_die_in(struct rect r, enum die_kind kind)
{
    int size = MIN(r.w, r.h);
    struct die_view view = {
        .kind = kind, .value = die_sides[kind],
        .turn = die_at_rest(kind, die_sides[kind], 0),
        .middle = { UI_SUBPIXELS(rect_mid_x(r)), UI_SUBPIXELS(rect_mid_y(r)) },
        .radius = UI_SUBPIXELS(size) * 46 / 100,
    };

    die_draw(&view);
}

static void draw_set(struct rect r)
{
    int count = set_dice(&edited);

    ui_fill_round(r, ui_metrics.radius, ui_colors.surface);
    r = rect_inset(r, ui_metrics.gap / 2, ui_metrics.gap / 2);
    if (count == 0) {
        ui_text(r, ui_tr(TABLETOP_ADD_A_DIE), ui_colors.text_dim, UI_CENTER);
        return;
    }
    ui_icon_button(rect_centered(rect_cut_right(&r, ui_metrics.icon * 3 / 2),
                                 ui_metrics.icon * 3 / 2,
                                 ui_metrics.icon * 3 / 2),
                   UI_ICON_TRASH, UI_SECONDARY, ID_CLEAR);
    rect_cut_right(&r, ui_metrics.gap / 2);
    for (int die = 0; die < count; die++) {
        struct rect place = tray_place(r, die, count);
        int id = ID_DICE + die;

        ui_target(place, id);
        draw_die_in(place, set_die_kind(&edited, die));
        if (ui_is_focused(id))
            ui_outline_round(place, ui_metrics.radius, 2, ui_colors.accent);
    }
}

static void draw_kind(struct rect r, enum die_kind kind)
{
    char name[8];

    ui_card(r, ID_KINDS + kind);
    r = rect_inset(r, 2, 2);
    if (!UI_SMALL) {
        rb->snprintf(name, sizeof(name), "d%d", die_sides[kind]);
        if (ui_line_that_fits(r.w, name, NULL) == NULL)
            rb->snprintf(name, sizeof(name), "%d", die_sides[kind]);
        ui_text(rect_cut_bottom(&r, ui_metrics.text), name,
                ui_colors.text_dim, UI_CENTER);
    }
    draw_die_in(r, kind);
}

static void draw_bottom(struct rect r)
{
    struct rect modifier = rect_cut_left(&r, r.w * 6 / 10);
    char text[8] = "+0";

    if (edited.modifier)
        rb->snprintf(text, sizeof(text), "%+d", edited.modifier);
    ui_icon_button(rect_cut_left(&modifier, modifier.w / 3), UI_ICON_MINUS,
                   UI_SECONDARY, ID_LESS);
    ui_icon_button(rect_cut_right(&modifier, modifier.w / 2), UI_ICON_PLUS,
                   UI_SECONDARY, ID_MORE);
    ui_text(modifier, text,
            edited.modifier ? ui_colors.text : ui_colors.text_dim, UI_CENTER);
    rect_cut_left(&r, ui_metrics.gap);
    ui_button(r, ui_tr(TABLETOP_ROLL), UI_PRIMARY, ID_ROLL);
}

static void draw(void)
{
    struct rect area = ui_screen_area(), kinds;
    char label[SET_LABEL];

    set_label(label, &edited);
    ui_say_changes(((struct rect){ 0, 0, LCD_WIDTH, ui_metrics.header }));
    ui_header_action(&area, label[0] ? label : ui_tr(TABLETOP_NO_DICE), true,
                     UI_ICON_BOOKMARK, ID_SAVE);
    draw_hint(&area);
    draw_bottom(ui_cut_button_row(&area));
    draw_set(rect_cut_top(&area, area.h * 4 / 10));
    rect_cut_top(&area, ui_metrics.gap);
    kinds = area;
    bool mirrored = ui_mirror_pause();  /* dice stay as they lie */
    for (int kind = 0; kind < DIE_KINDS; kind++)
        draw_kind(rect_cell(kinds, kind % KIND_COLUMNS, KIND_COLUMNS,
                            kind / KIND_COLUMNS, DIE_KINDS / KIND_COLUMNS,
                            ui_metrics.gap / 2), kind);
    ui_mirror_resume(mirrored);
}

/* ---- events ---- */

static void use_edited(void)
{
    if (!set_is_good(&edited) || set_equals(&edited, &state.roll.set))
        return;
    state_use_set(&edited);
    tray_stop();
}

static void save_set(void)
{
    char label[SET_LABEL], text[SET_LABEL + 32];

    if (!set_is_good(&edited))
        return;
    set_label(label, &edited);
    ui_text_id result = saved_find(&edited) >= 0 ? TABLETOP_SAVED_ALREADY
                        : saved_add(&edited) ? TABLETOP_SAVED
                        : TABLETOP_NO_ROOM_FOR;
    rb->snprintf(text, sizeof(text), ui_tr(result), label);
    ui_toast(text);
}

static void open_menu(void)
{
    const char *const entries[] = { ui_tr(TABLETOP_SAVE_SET) };

    if (dice_menu(ui_tr(TABLETOP_DICE), entries, ARRAYLEN(entries)) == 0)
        save_set();
}

static void add(enum die_kind kind)
{
    if (set_dice(&edited) == MAX_DICE)
        ui_toast(ui_tr(TABLETOP_MOST_DICE));
    set_add(&edited, kind);
}

static void activate(int target)
{
    if (target >= ID_DICE)
        set_remove(&edited, set_die_kind(&edited, target - ID_DICE));
    else if (target >= ID_KINDS)
        add(target - ID_KINDS);
    else if (target == ID_CLEAR) {
        memset(&edited, 0, sizeof(edited));
        ui_set_focus(ID_KINDS + DIE_6);
    } else if (target == ID_LESS || target == ID_MORE)
        set_change_modifier(&edited, target == ID_MORE ? 1 : -1);
    else if (target == ID_SAVE)
        save_set();
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU) {
        open_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_ROLL && set_is_good(&edited)) {
        roll_from_above();
        return true;
    }
    activate(event->target);
    use_edited();
    return true;
}

void set_edit_open(void)
{
    static const struct ui_screen set_edit_screen = {
        .name = "set", .draw = draw, .event = event,
    };

    edited = state.roll.set;
    ui_push(&set_edit_screen);
    ui_set_focus(ID_KINDS + DIE_6);
}
