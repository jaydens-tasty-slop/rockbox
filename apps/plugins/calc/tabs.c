/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"

#ifdef CALC_PAGES

/* No tabs: the tools are a screen that the menu opens */
void tabs_draw(struct rect *area)
{
    ui_header(area, ui_tr(CALC_TAB_TOOLS), false);
}
bool tabs_event(const struct ui_event *event) { (void)event; return false; }
bool tabs_have_focus(void) { return false; }
int tabs_direction(void) { return 0; }

#else

static const ui_text_id names[TAB_COUNT] = {
    [TAB_BASIC] = CALC_TAB_BASIC,
    [TAB_SCIENTIFIC] = CALC_TAB_SCIENTIFIC,
    [TAB_TOOLS] = CALC_TAB_TOOLS,
};

/* For a font too large for the names */
static const char *const short_names[TAB_COUNT] = {
    [TAB_BASIC] = "1+2",
    [TAB_SCIENTIFIC] = "f(x)",
    [TAB_TOOLS] = "...",
};

static bool names_fit(int width)
{
    for (int i = 0; i < TAB_COUNT; i++)
        if (ui_text_width(ui_tr(names[i])) + 4 > width)
            return false;
    return true;
}

static bool keep_focus;
static int direction;

void tabs_draw(struct rect *area)
{
    struct rect bar = *area;
    const char *texts[TAB_COUNT];

    bar.h = ui_metrics.header;
    bar = rect_inset(bar, 0, UI_SMALL ? 0 : 5);
    bar = ui_inside_corners(bar, bar.h / 2);
    ui_header(area, "", false);
    rect_cut_left(&bar, (UI_TOUCH ? ui_metrics.header : ui_metrics.icon) +
                        ui_metrics.gap);
    ui_tr_all(texts, names, TAB_COUNT);
    for (int i = 0; i < TAB_COUNT; i++)
        ui_name(ID_TABS + i, texts[i]);
    ui_segments(bar, names_fit(bar.w / TAB_COUNT) ? texts : short_names,
                TAB_COUNT, state.tab, ID_TABS);
}

static void show_tab(int tab)
{
    if (tab < 0 || tab >= TAB_COUNT || tab == state.tab)
        return;
    direction = (tab > state.tab) != ui_mirrored ? 1 : -1;
    state.tab = tab;
    ui_replace(tab == TAB_TOOLS ? &tools_screen : &calculator_screen);
    if (keep_focus)
        ui_set_focus(ID_TABS + tab);
    keep_focus = false;
}

/* A flick or a pull across more than down */
static bool is_swipe(const struct ui_event *event)
{
    int across = abs(event->x - event->start_x);

    return event->type == UI_TOUCH_UP && across > LCD_WIDTH / 5 &&
           across > 2 * abs(event->y - event->start_y);
}

bool tabs_event(const struct ui_event *event)
{
    int tab = event->target - ID_TABS;

    if (is_swipe(event)) {
        bool to_left = event->x < event->start_x;
        show_tab(state.tab + (to_left != ui_mirrored ? 1 : -1));
        return true;
    }
    if (event->type != UI_ACTIVATE || tab < 0 || tab >= TAB_COUNT)
        return false;
    keep_focus = true;
    show_tab(tab);
    return true;
}

bool tabs_have_focus(void)
{
    return keep_focus;
}

int tabs_direction(void)
{
    return direction;
}

#endif
