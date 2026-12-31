/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Tools tab: a list of the other pages. */
#include "app.h"
#include "label.h"

static const struct {
    const char *sign;                   /* label.h; its icon */
    ui_text_id label;
    const struct ui_screen *screen;     /* NULL: the app's menu */
} tools[] = {
#ifdef CALC_ALL_TOOLS
    { "f(x)", CALC_GRAPH, &graph_screen },
    { "x" LABEL_RAISE "2", CALC_QUADRATIC, &quadratic_screen },
    { "x,y", CALC_TWO_EQUATIONS, &pair_screen },
    { "x=", CALC_SOLVE, &solve_screen },
    { "0x", CALC_PROGRAMMER, &bits_screen },
    { "cm", CALC_UNITS, &units_screen },
    { SIGN_OHM, CALC_RESISTOR_COLORS, &resistor_screen },
    { SIGN_OHM SIGN_OHM, CALC_SERIES_PARALLEL, &together_screen },
    { "mA", CALC_LED_RESISTOR, &led_screen },
#endif
    { SIGN_EQUALS, CALC_HISTORY, &history_screen },
    { "?", CALC_SETTINGS_HELP, NULL },
};

static void draw_row(struct rect r, int index, bool focused)
{
    struct rect sign = rect_cut_left(&r, label_width("f(x)") + 2);

    (void)focused;
    label_draw(sign, tools[index].sign, ui_colors.accent, UI_CENTER);
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, ui_tr(tools[index].label), ui_colors.text, UI_LEFT);
}

static struct ui_list list = {
    .count = ARRAYLEN(tools), .draw_row = draw_row, .first_id = ID_ROWS,
};

static struct ui_anim page_slide;

static void tools_enter(void)
{
    ui_use_colors(NULL, 0);             /* a tool may have had its own */
    if (tabs_direction() && state.tab == TAB_TOOLS)
        ui_anim_page_in(&page_slide, tabs_direction() * LCD_WIDTH);
    list.selected = MIN(MAX(state.tool, 0), list.count - 1);
    if (!tabs_have_focus())
        ui_set_focus(ID_ROWS + list.selected);
}

static void tools_draw(void)
{
    struct rect area = ui_screen_area();

    tabs_draw(&area);
    rect_cut_top(&area, ui_metrics.gap);
    if (ui_anim_running(&page_slide)) {
        ui_animate((struct rect){ 0, area.y, LCD_WIDTH, LCD_HEIGHT - area.y });
        area = rect_offset(area, ui_anim_value(&page_slide), 0);
    }
    ui_list(area, &list);
}

static bool tools_event(const struct ui_event *event)
{
    if (tabs_event(event))
        return true;
    if (event->type == UI_KEY_MENU) {
        open_app_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);

    list.selected = state.tool = event->target - ID_ROWS;
    if (tools[list.selected].screen)
        ui_push(tools[list.selected].screen);
    else
        open_app_menu();
    return true;
}

const struct ui_screen tools_screen = {
    .name = "tools", .enter = tools_enter, .draw = tools_draw,
    .event = tools_event,
};
