/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Finding an element by its name, symbol or number. */
#include "app.h"
#include "search.h"

enum { ID_QUERY = 1, ID_CLEAR, ID_FIRST_FOUND };

static char query[QUERY_SIZE];
static unsigned char found[ELEMENT_COUNT];      /* their numbers */
static struct ui_list found_list;

static void find(void)
{
    found_list.count = search_elements(query, found);
    found_list.selected = 0;
    found_list.area.h = 0;              /* from the top again */
    ui_redraw();
}

static void draw_found_row(struct rect r, int index, bool focused)
{
    int number = found[index];
    int side = MIN(r.h - 2, ui_metrics.text * 2);
    struct rect chip = rect_centered(rect_cut_left(&r, side), side, r.h - 4);
    char text[16];

    (void)focused;
    ui_fill_round(chip, UI_SMALL ? 2 : 6,
                  tint_of(category_of(number)));
    ui_text(chip, get_fact(number, SYMBOL, text, sizeof(text)),
            ui_colors.text, UI_CENTER);
    rect_cut_left(&r, ui_metrics.gap);

    rb->snprintf(text, sizeof(text), "%d", number);
    ui_text(rect_cut_right(&r, ui_text_width("888")), text,
            ui_colors.text_dim, UI_RIGHT);
    ui_text(r, name_of(number), ui_colors.text, UI_LEFT);
}

static void draw_query(struct rect r)
{
    if (query[0]) {
        ui_icon_button(rect_cut_right(&r, r.h), UI_ICON_CLOSE, UI_SECONDARY,
                       ID_CLEAR);
        rect_cut_right(&r, ui_metrics.gap);
    }
    ui_card(r, ID_QUERY);
    r = rect_inset(r, ui_metrics.gap, 0);
    ui_icon(rect_centered(rect_cut_left(&r, ui_metrics.icon),
                          ui_metrics.icon, ui_metrics.icon),
            UI_ICON_SEARCH, ui_colors.text_dim);
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, query[0] ? query : ui_tr(UI_SMALL ? PERIODIC_TYPE
                                                 : PERIODIC_TYPE_WHAT),
            query[0] ? ui_colors.text : ui_colors.text_dim, UI_LEFT);
}

static void find_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(PERIODIC_FIND), false);
    ui_key_hint(&area, ui_tr(UI_OPEN),
                query[0] ? NULL : ui_tr(PERIODIC_NEXT_LETTER));
    rect_cut_top(&area, ui_metrics.gap / 2);
    draw_query(rect_cut_top(&area, UI_SMALL ? ui_metrics.row
                                            : ui_metrics.target));
    rect_cut_top(&area, ui_metrics.gap);
    if (found_list.count > 0)
        ui_list(area, &found_list);
    else
        ui_message(area, UI_ICON_SEARCH, ui_tr(PERIODIC_NOTHING_FOUND),
                   ui_tr(PERIODIC_TRY_PART));
}

static void change_query(void)
{
    char text[sizeof(query)];

    rb->strlcpy(text, query, sizeof(text));
    if (!ui_edit_text(text, sizeof(text)))
        return;
    rb->strlcpy(query, text, sizeof(query));
    find();
    ui_set_focus(found_list.count ? ID_FIRST_FOUND : ID_QUERY);
}

static void clear_query(void)
{
    query[0] = '\0';
    find();
    ui_set_focus(ID_QUERY);
}

/* With keys, all 118 are a long way: Right skips to the next letter */
static bool skip_letter(void)
{
    int index = ui_focus() - ID_FIRST_FOUND;
    ucschar_t letter;

    if (query[0] || index < 0)
        return false;
    letter = letter_in_list(found[index]);
    while (index < found_list.count && letter_in_list(found[index]) == letter)
        index++;
    index %= found_list.count;
    found_list.selected = index;
    ui_list_show(&found_list, index);
    ui_set_focus(ID_FIRST_FOUND + index);
    ui_redraw();
    return true;
}

static bool find_event(const struct ui_event *event)
{
    if (event->type == ui_onward_key() && skip_letter())
        return true;
    if (event->type != UI_ACTIVATE)
        return found_list.count > 0 && ui_list_event(&found_list, event);
    if (event->target == ID_QUERY)
        change_query();
    else if (event->target == ID_CLEAR)
        clear_query();
    else {
        found_list.selected = event->target - ID_FIRST_FOUND;
        open_card(found[found_list.selected]);
    }
    return true;
}

static const struct ui_screen find_screen = {
    .name = "find", .enter = share_colors, .draw = find_draw,
    .event = find_event,
};

void open_find(void)
{
    sort_elements();
    query[0] = '\0';
    found_list = (struct ui_list){
        .draw_row = draw_found_row, .first_id = ID_FIRST_FOUND,
    };
    find();
    ui_push(&find_screen);
}
