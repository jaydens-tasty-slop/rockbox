/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "facts.h"
#include "rows.h"
#include "plugintexts/filetools.h"

#define MAX_FACTS  28
#define TEXT_SIZE  2048
#define FIRST_ID   1000                 /* beyond a screen's own */

static struct { const char *label; uint16_t value; uint8_t action; }
facts[MAX_FACTS];
static int count;
static char text[TEXT_SIZE];
static int text_used;

/* ---- filling ---- */

void facts_clear(void)
{
    count = text_used = 0;
}

void facts_add_action(const char *label, const char *value, int action)
{
    int room = TEXT_SIZE - text_used;

    if (count == MAX_FACTS || room < 2)
        return;
    facts[count].label = label;
    facts[count].value = text_used;
    facts[count++].action = action;
    text_used += MIN((int)rb->strlcpy(text + text_used, value, room),
                     room - 1) + 1;
}

void facts_add(const char *label, const char *value)
{
    if (value && *value)
        facts_add_action(label, value, 0);
}

static const char *value_of(int index)
{
    return text + facts[index].value;
}

/* ---- all of a value ---- */

static int read_index;

/* One row as high as the text, so that long ones scroll */
static void draw_value(struct rect r, int index, bool focused)
{
    (void)index;
    (void)focused;
    ui_text_wrapped(r, value_of(read_index), ui_colors.text, UI_LEFT);
}

static struct ui_list value_list = { .count = 1, .draw_row = draw_value };

static void value_enter(void)
{
    value_list = (struct ui_list){ .count = 1, .draw_row = draw_value };
}

static void value_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, facts[read_index].label, false);
    /* as wide as the list's rows are */
    value_list.row_height = ui_text_wrapped_height(
        area.w - 2 * ui_metrics.gap - 4, value_of(read_index)) +
        ui_metrics.gap;
    ui_list(area, &value_list);
}

static bool value_event(const struct ui_event *event)
{
    return ui_list_event(&value_list, event);
}

static const struct ui_screen value_screen = {
    .name = "value", .enter = value_enter, .draw = value_draw,
    .event = value_event,
};

void facts_show_value(int index)
{
    if (index >= count)
        return;
    read_index = index;
    ui_push(&value_screen);
}

/* ---- the list ---- */

static void fact_row(struct rect r, int index, bool focused)
{
    (void)focused;
    draw_fact_row(r, facts[index].label, value_of(index),
                  facts[index].action != 0);
}

static struct ui_list list = { .draw_row = fact_row, .first_id = FIRST_ID };

void facts_show_top(void)
{
    list = (struct ui_list){ .draw_row = fact_row, .first_id = FIRST_ID };
}

void facts_draw(struct rect r)
{
    list.count = count;
    list.row_height = two_line_row_height();
    ui_list(r, &list);
}

const char *facts_hint(void)
{
    int index = ui_focus() - FIRST_ID;

    return index >= 0 && index < count && facts[index].action
           ? ui_tr(UI_OPEN) : ui_tr(FILES_SHOW_ALL);
}

bool facts_event(const struct ui_event *event, int *action)
{
    *action = 0;
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);

    int index = event->target - FIRST_ID;
    if (index < 0 || index >= count)
        return false;
    *action = facts[index].action;
    if (*action == 0)
        facts_show_value(index);
    return true;
}
