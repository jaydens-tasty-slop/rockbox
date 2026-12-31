/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Units: a number on one card, the same in another unit on the other. */
#include "app.h"
#include "display.h"
#include "label.h"
#include "number.h"
#include "units.h"

enum { ID_KIND = ID_OWN, ID_FROM_UNIT, ID_NUMBER, ID_SWAP, ID_TO_UNIT };

#define MAX_CHOICES 16

static const struct unit_kind *current_kind(void)
{
    return &unit_kinds[state.units.kind];
}

static const struct unit *from_unit(void)
{
    return &current_kind()->units[state.units.from];
}

static const struct unit *to_unit(void)
{
    return &current_kind()->units[state.units.to];
}

/* ---- drawing ---- */

static const char *unit_symbol(const struct unit *unit)
{
    return unit->symbol_text ? ui_tr(unit->symbol_text) : unit->symbol;
}

/* A name that opens a list of others */
static void draw_choice(struct rect r, const char *name, int id)
{
    int size = ui_metrics.icon * 3 / 4;

    ui_card(r, id);
    r = rect_inset(r, ui_metrics.gap, 0);
    ui_icon(rect_centered(rect_cut_right(&r, size), size, size), UI_ICON_DOWN,
            ui_colors.text_dim);
    ui_text(r, name, ui_colors.text, UI_LEFT);
}

static void draw_value(struct rect r, const char *text, const char *symbol,
                       ui_color color, int id)
{
    int height = MIN(r.h * 3 / 5, UI_SMALL ? 16 : 32);
    int symbol_width = ui_text_width(symbol);
    bool mirrored = ui_mirror_pause();  /* a number stands before its unit */

    if (id)
        ui_card(r, id);
    r = rect_inset(r, ui_metrics.gap, 0);
    struct rect unit = rect_cut_right(&r, symbol_width);
    rect_cut_right(&r, ui_metrics.gap);
    struct rect number = rect_centered(r, r.w, height);
    number_draw(number, text, color);
    /* it stands on the same line as the digits */
    unit.y = rect_bottom(number) - ui_metrics.text + ui_metrics.text / 5;
    unit.h = ui_metrics.text;
    ui_text(unit, symbol, ui_colors.text_dim, UI_LEFT);
    ui_mirror_resume(mirrored);
}

static void format_result(char *text)
{
    double result;

    if (unit_convert(state.units.value, from_unit(), to_unit(), &result)) {
        number_format(text, result, UI_SMALL ? 8 : 10);
        number_group(text);
    } else
        rb->strcpy(text, "-");
}

static void units_draw(void)
{
    struct rect area = ui_screen_area();
    char text[NUMBER_TEXT_SIZE];
    int gap = ui_metrics.gap, choice = UI_SMALL ? ui_metrics.text + 3
                                                : ui_metrics.button * 4 / 5;

    ui_header(&area, ui_tr(CALC_UNITS), false);
    ui_key_hint(&area, ui_tr(UI_CHANGE), NULL);
    draw_choice(rect_cut_top(&area, choice), ui_tr(current_kind()->name),
                ID_KIND);
    rect_cut_top(&area, gap);

    struct rect swap = rect_centered(area, choice * (UI_SMALL ? 3 : 2), choice);
    struct rect upper = rect_row(area, 0, 2, choice + 2 * gap);
    struct rect lower = rect_row(area, 1, 2, choice + 2 * gap);

    draw_choice(rect_cut_top(&upper, choice), ui_tr(from_unit()->name),
                ID_FROM_UNIT);
    rect_cut_top(&upper, gap / 2);
    number_format(text, state.units.value, UI_SMALL ? 8 : 10);
    number_group(text);
    draw_value(upper, text, unit_symbol(from_unit()), ui_colors.text,
               ID_NUMBER);

    ui_button(swap, ui_tr(CALC_SWAP), UI_SECONDARY, ID_SWAP);

    draw_choice(rect_cut_top(&lower, choice), ui_tr(to_unit()->name),
                ID_TO_UNIT);
    rect_cut_top(&lower, gap / 2);
    format_result(text);
    ui_say_changes(lower);
    draw_value(lower, text, unit_symbol(to_unit()), ui_colors.accent, 0);
}

/* ---- choosing ---- */

static void set_kind(int kind)
{
    state.units.kind = kind;
    state.units.from = unit_kinds[kind].usual_from;
    state.units.to = unit_kinds[kind].usual_to;
}

static void choose_kind(void)
{
    const char *names[MAX_CHOICES];
    int count = MIN(unit_kind_count, MAX_CHOICES);

    for (int i = 0; i < count; i++)
        names[i] = ui_tr(unit_kinds[i].name);
    int kind = ui_choose(ui_tr(CALC_UNITS_OF), names, count,
                         state.units.kind);
    if (kind >= 0 && kind != state.units.kind)
        set_kind(kind);
}

static void choose_unit(int title, int *unit)
{
    const char *names[MAX_CHOICES];
    int count = MIN(current_kind()->count, MAX_CHOICES);

    for (int i = 0; i < count; i++)
        names[i] = ui_tr(current_kind()->units[i].name);
    int chosen = ui_choose(ui_tr(title), names, count, *unit);
    if (chosen >= 0)
        *unit = chosen;
}

static void value_done(const char *tokens, double number)
{
    (void)tokens;
    state.units.value = number;
}

static void change_value(void)
{
    static struct entry_request entry = { .done = value_done };

    entry.title = ui_tr(from_unit()->name);
    entry_open_number(&entry, state.units.value);
}

static void swap_units(void)
{
    int from = state.units.from;

    state.units.from = state.units.to;
    state.units.to = from;
}

static bool units_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU) {
        open_app_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    switch (event->target) {
    case ID_KIND:
        choose_kind();
        return true;
    case ID_FROM_UNIT:
        choose_unit(CALC_FROM, &state.units.from);
        return true;
    case ID_TO_UNIT:
        choose_unit(CALC_TO, &state.units.to);
        return true;
    case ID_NUMBER:
        change_value();
        return true;
    case ID_SWAP:
        swap_units();
        return true;
    default:
        return false;
    }
}

static void units_enter(void)
{
    if (ui_focus() == 0)
        ui_set_focus(ID_NUMBER);
}

const struct ui_screen units_screen = {
    .name = "units", .enter = units_enter, .draw = units_draw,
    .event = units_event,
};
