/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_options.h"

#define ID_OPTIONS 1

static const struct card_options *shown;

static bool is_on_or_off(const struct card_option *option)
{
    return !option->choices && !option->numbers;
}

static void draw_option(struct rect r, int index, bool focused)
{
    const struct card_option *option = &shown->options[index];

    (void)focused;
    if (option->choices) {
        ui_list_row(r, UI_ICON_NONE, ui_tr(option->label),
                    ui_tr(option->choices[*option->value]));
        return;
    }
    if (option->numbers) {
        char number[4];
        rb->snprintf(number, sizeof(number), "%d",
                     option->numbers[*option->value]);
        ui_list_row(r, UI_ICON_NONE, ui_tr(option->label), number);
        return;
    }
    ui_toggle(rect_cut_right(&r, UI_SMALL ? 20 : 44), *option->value);
    ui_list_row(r, UI_ICON_NONE, ui_tr(option->label), NULL);
}

static struct ui_list list = {
    .draw_row = draw_option, .first_id = ID_OPTIONS,
};

static void options_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(CARDS_OPTIONS), false);
    ui_key_hint_if_room(&area, ui_tr(UI_CHANGE));
    ui_list(area, &list);
}

static bool options_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        int index = event->target - ID_OPTIONS;
        const struct card_option *option = &shown->options[index];

        *option->value = (*option->value + 1) %
                         (is_on_or_off(option) ? 2 : option->count);
        shown->changed(index);
        return true;
    }
    return ui_list_event(&list, event);
}

static const struct ui_screen options_screen = {
    .name = "options", .draw = options_draw, .event = options_event,
};

void card_options_open(const struct card_options *options)
{
    shown = options;
    list.count = options->count;
    ui_push(&options_screen);
}
