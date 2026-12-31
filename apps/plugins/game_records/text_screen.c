/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A page of text: a long comment, or the details of a game */
#include "records.h"

char records_page[RECORDS_PAGE_SIZE];
static int page_title;
static void (*fill_page)(void);

/* The list only scrolls: its rows are the text's lines */
static void draw_nothing(struct rect r, int index, bool focused)
{
    (void)r;
    (void)index;
    (void)focused;
}

static struct ui_list lines;

void records_show_page(int title, void (*fill)(void))
{
    page_title = title;
    fill_page = fill;
    lines = (struct ui_list) { .draw_row = draw_nothing };
    ui_push(&records_text_screen);
}

static void text_draw(void)
{
    struct rect area = ui_screen_area(), page, previous;
    int height;

    if (fill_page)
        fill_page();
    ui_header(&area, ui_tr(page_title), false);
    page = area;
    rect_cut_right(&page, ui_metrics.gap);      /* the scrollbar's */
    height = ui_text_wrapped_height(page.w, records_page);
    lines.row_height = ui_metrics.text;
    lines.count = (height + ui_metrics.text - 1) / ui_metrics.text;
    ui_list(area, &lines);
    page.y -= ui_anim_value(&lines.scroll);
    page.h = height + ui_metrics.text;
    previous = ui_clip(area);
    ui_text_wrapped(page, records_page, ui_colors.text, UI_LEFT);
    ui_clip_restore(previous);
}

static bool text_event(const struct ui_event *event)
{
    return ui_list_event(&lines, event);
}

const struct ui_screen records_text_screen = {
    .name = "text", .draw = text_draw, .event = text_event,
};
