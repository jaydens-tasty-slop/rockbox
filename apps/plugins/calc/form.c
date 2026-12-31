/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "display.h"
#include "form.h"
#include "label.h"
#include "number.h"

#define FIELD_DIGITS 8                  /* a card is narrow */

/* ---- drawing ---- */

static const char *field_label(const struct form_field *field)
{
    return field->label ? field->label : ui_tr(field->text);
}

static void draw_field(struct rect r, const struct form_field *field, int id)
{
    char text[NUMBER_TEXT_SIZE];
    bool is_low = UI_SMALL || has_large_font();
    int height = ui_metrics.text *
                 (has_large_font() ? 12 : UI_SMALL ? 15 : 17) / 20;

    ui_card(r, id);
    r = rect_inset(r, UI_SMALL ? 3 : ui_metrics.gap, is_low ? 1 : 5);
    label_draw(rect_cut_top(&r, ui_metrics.text), field_label(field),
               ui_colors.text_dim, UI_LEFT);
    if (!field->number) {
        expression_draw(r, field->function, EXPRESSION_NO_CURSOR,
                        ui_colors.text);
        return;
    }
    number_format(text, *field->number, FIELD_DIGITS);
    number_group(text);
    number_draw(rect_centered(r, r.w, height), text, ui_colors.text);
}

static int field_height(void)
{
    if (has_large_font())
        return ui_metrics.text * 7 / 4;
    return 2 * ui_metrics.text + (UI_SMALL ? 3 : 14);
}

void form_draw(const struct form *form)
{
    struct rect area = ui_screen_area();
    int gap = UI_SMALL ? 2 : ui_metrics.gap;
    int rows = (form->count + form->columns - 1) / form->columns;

    ui_header(&area, ui_tr(form->title), false);
    ui_key_hint(&area, ui_tr(UI_CHANGE), NULL);
    if (form->formula) {
        label_draw(rect_cut_top(&area, ui_metrics.text + gap), form->formula,
                   ui_colors.text, UI_CENTER);
        rect_cut_top(&area, gap);
    }

    struct rect fields =
        rect_cut_top(&area, rows * (field_height() + gap) - gap);
    for (int i = 0; i < form->count; i++)
        draw_field(rect_cell(fields, i % form->columns, form->columns,
                             i / form->columns, rows, gap),
                   &form->fields[i], ID_OWN + i);
    rect_cut_top(&area, 2 * gap);
    form->draw_results(area);
}

static bool is_number_text(const char *text)
{
    for (; *text; text++)
        if (!rb->strchr("0123456789.,-E", *text))
            return false;
    return true;
}

void form_result(struct rect *area, const char *name, const char *value)
{
    int height = ui_metrics.text * 5 / 4;
    int space = UI_SMALL ? 3 : 12;

    if (area->h < 2 * (height + space))     /* a large font: closer together */
        space = 1;
    struct rect line = rect_cut_top(area, height + space), whole = line;
    struct rect name_area = rect_cut_left(&line, label_width(name));

    if (line.h < height)
        return;
    ui_say_changes(whole);
    label_draw(name_area, name, ui_colors.text_dim, UI_LEFT);
    rect_cut_left(&line, ui_metrics.gap);
    if (is_number_text(value))
        number_draw(rect_centered(line, line.w, height), value,
                    ui_colors.accent);
    else
        label_draw(line, value, ui_colors.accent, UI_RIGHT);
}

void form_number(struct rect *area, const char *name, double value)
{
    char text[NUMBER_TEXT_SIZE];

    number_format(text, value, UI_SMALL ? 10 : NUMBER_SHOWN_DIGITS);
    number_group(text);
    form_result(area, name, text);
}

void form_message(struct rect area, const char *text)
{
    ui_say_changes(area);
    ui_text_wrapped(area, text, ui_colors.text_dim, UI_CENTER);
}

/* ---- changing a field ---- */

static const struct form *current_form;
static const struct form_field *current_field;

static void field_done(const char *tokens, double number)
{
    if (current_field->number)
        *current_field->number = number;
    else
        rb->strlcpy(current_field->function, tokens, EDITOR_MAX_TOKENS + 1);
    if (current_form->changed)
        current_form->changed();
}

/* The header draws no signs: the label up to its first */
static void copy_plain_text(char *text, const char *label, int size)
{
    rb->strlcpy(text, label, size);
    for (; *text; text++)
        if ((unsigned char)*text < ' ')
            *text = '\0';
}

static void change_field(const struct form *form, int index)
{
    static struct entry_request entry;
    static char title[24];
    const struct form_field *field = &form->fields[index];

    current_form = form;
    current_field = field;
    if (field->label)
        copy_plain_text(title, field->label, sizeof(title));
    entry = (struct entry_request){
        .title = field->label ? title : ui_tr(field->text),
        .is_function = !field->number, .done = field_done,
    };
    if (field->number)
        entry_open_number(&entry, *field->number);
    else
        entry_open(&entry, field->function);
}

bool form_event(const struct form *form, const struct ui_event *event)
{
    int index = event->target - ID_OWN;

    if (event->type == UI_KEY_MENU) {
        open_app_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE || index < 0 || index >= form->count)
        return false;
    if (!form->choose || !form->choose(index))
        change_field(form, index);
    return true;
}
