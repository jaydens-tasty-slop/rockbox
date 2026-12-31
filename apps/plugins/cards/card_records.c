/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_records.h"

void card_record_number(struct card_record *record, const char *label,
                        uint32_t number)
{
    record->label = label;
    rb->snprintf(record->value, sizeof(record->value), "%lu",
                 (unsigned long)number);
}

void card_record_best(struct card_record *record, const char *label,
                      uint32_t number)
{
    card_record_number(record, label, number);
    if (number == 0)
        rb->strlcpy(record->value, "-", sizeof(record->value));
}

void card_record_percent(struct card_record *record, const char *label,
                         uint32_t part, uint32_t whole)
{
    record->label = label;
    rb->snprintf(record->value, sizeof(record->value), "%d%%",
                 (int)((uint64_t)part * 100 / MAX(whole, 1)));
}

static const struct card_record *listed;

static void draw_row(struct rect r, int index, bool focused)
{
    (void)focused;
    ui_list_row(r, UI_ICON_NONE, listed[index].label, listed[index].value);
}

static struct ui_list list = { .draw_row = draw_row };

static bool is_list_wanted(struct rect area, int count)
{
    int rows = (count + 1) / 2;

    return ui_has_large_font() &&
           area.h / rows < 2 * ui_metrics.text + 2 * ui_metrics.gap;
}

void card_records_draw(struct rect area, const struct card_record *records,
                       int count, int highlighted)
{
    if (is_list_wanted(area, count)) {
        listed = records;
        list.count = count;
        ui_list(area, &list);
        return;
    }
    for (int i = 0; i < count; i++)
        ui_tile(rect_cell(area, i % 2, 2, i / 2, (count + 1) / 2,
                          ui_metrics.gap),
                records[i].label, records[i].value,
                i == highlighted ? ui_colors.positive : ui_colors.text, 0);
}

bool card_records_event(const struct ui_event *event)
{
    return list.count && ui_list_event(&list, event);
}
