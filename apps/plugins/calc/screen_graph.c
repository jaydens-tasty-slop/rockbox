/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The graph page. A finger moves the graph, or the point on the curve while
 * tracing. With keys Select goes from one use of the direction keys to the
 * next, and Select held opens the menu, which has the way out. */
#include "graph.h"
#include "display.h"
#include "maths.h"
#include "number.h"

enum { ID_CLOSER = ID_OWN, ID_FARTHER, ID_FIT, ID_TRACE, ID_FUNCTIONS };

enum mode { MODE_MOVE, MODE_ZOOM, MODE_TRACE, MODE_COUNT };

#define WORK_HZ         20
#define WORK_COLUMNS    40              /* in one tick */
#define ZOOM_STEP       1.5
#define GRID_PIXELS     (UI_SMALL ? 24 : 40)

static enum mode mode;
static struct rect graph_area;
static int trace_column, trace_function;
static int finger_x, finger_y;          /* where the last event left it */

/* The library has it in neither look; it reads on both */
static const ui_color third_color = 0x5B9BD5;

static ui_color curve_color(int function)
{
    return function == 0 ? ui_colors.accent
         : function == 1 ? ui_colors.positive : third_color;
}

/* ---- the grid ---- */

/* Lines run across for y, down for x */
static void draw_grid_line(int pixel, bool across, bool is_axis)
{
    struct rect line = graph_area;

    if (across) {
        line.y += pixel;
        line.h = 1;
    } else {
        line.x += pixel;
        line.w = 1;
    }
    ui_fill(line, is_axis ? ui_colors.text_dim : ui_colors.surface_high);
}

static void draw_grid_number(int pixel, bool across, double number)
{
    char text[NUMBER_TEXT_SIZE];
    struct rect r = graph_area;

    r.h = ui_metrics.text;
    r.y = across ? graph_area.y + pixel - r.h - 1
                 : rect_bottom(graph_area) - r.h;
    if (!ui_visible(r))                 /* before the slow part */
        return;
    number_format(text, number, 6);
    ui_number_signs(text);
    r.w = ui_text_width(text);
    if (across)                         /* beside the y axis */
        r.x += 2;
    else
        r.x += pixel - r.w / 2;
    ui_text(r, text, ui_colors.text_dim, UI_LEFT);
}

static void draw_grid(bool across)
{
    int size = across ? graph_area.h : graph_area.w;
    double units = across ? state.graph.units_per_pixel_y
                          : state.graph.units_per_pixel_x;
    double center = across ? state.graph.center_y : state.graph.center_x;
    double step = graph_grid_step(units, GRID_PIXELS);
    double first = maths_floor((center - size * units / 2) / step) + 1;

    for (int i = 0; i <= size / GRID_PIXELS + 1; i++) {
        double number = (first + i) * step;
        int pixel = across ? graph_row(number) : graph_column(number);

        if (pixel < 0 || pixel >= size)
            continue;
        draw_grid_line(pixel, across, first + i == 0);
        /* clear of the corners, where the two rows of numbers meet */
        if (first + i != 0 && pixel > ui_metrics.text &&
            pixel < size - ui_metrics.text * 3 / 2)
            draw_grid_number(pixel, across, number);
    }
}

/* ---- the curves ---- */

/* From one edge right to the other in one column: a jump, like the tangent's
 * at 90 degrees, not a line */
static bool jumps(int row, int next_row)
{
    int low = MIN(row, next_row), high = MAX(row, next_row);

    return low < 0 && high >= graph_area.h;
}

static void draw_curve(int function)
{
    int thickness = UI_SMALL ? 1 : 2;
    int last_row = 0;
    bool has_last = false;

    for (int column = 0; column < graph_area.w; column++) {
        int row = 0;
        bool has_value = graph_curve_row(function, column, &row);

        if (has_value && has_last && !jumps(last_row, row))
            ui_line(graph_area.x + column - 1, graph_area.y + last_row,
                    graph_area.x + column, graph_area.y + row, thickness,
                    curve_color(function));
        last_row = row;
        has_last = has_value;
    }
}

/* ---- tracing ---- */

/* x as few digits as tell two columns apart */
static double trace_x(void)
{
    double step = graph_grid_step(state.graph.units_per_pixel_x, 1) / 10;

    return maths_round(graph_x(trace_column) / step) * step;
}

static void draw_trace_numbers(struct rect r, bool has_value, double y)
{
    char x_text[NUMBER_TEXT_SIZE], y_text[NUMBER_TEXT_SIZE], text[96];

    number_format(x_text, trace_x(), 6);
    number_format(y_text, y, 6);
    ui_number_signs(x_text);
    ui_number_signs(y_text);
    ui_format(text, sizeof(text), ui_tr(CALC_TRACE_AT), x_text,
              has_value ? y_text : ui_tr(CALC_NO_VALUE));
    ui_fill_round(r, ui_metrics.radius, ui_colors.surface);
    rect_cut_left(&r, ui_metrics.gap);
    ui_say_changes(r);
    ui_text(r, text, curve_color(trace_function), UI_LEFT);
}

static void draw_trace(void)
{
    double y;
    bool has_value = graph_value_at(trace_function, trace_x(), &y);
    int x = graph_area.x + trace_column;
    struct rect numbers = graph_area;

    ui_fill((struct rect){ x, graph_area.y, 1, graph_area.h },
            ui_colors.outline);
    if (has_value) {
        int row = graph_area.y + graph_row(y), radius = UI_SMALL ? 2 : 5;
        ui_circle(x, row, radius + 2, ui_colors.background);
        ui_circle(x, row, radius, curve_color(trace_function));
    }
    draw_trace_numbers(rect_cut_top(&numbers, ui_metrics.text + 4), has_value,
                       y);
}

/* ---- the screen ---- */

static void draw_controls(struct rect bar)
{
    const int count = 4;
    int gap = ui_metrics.gap;

    ui_icon_button(rect_column(bar, 0, count, gap), UI_ICON_MINUS,
                   UI_SECONDARY, ID_FARTHER);
    ui_icon_button(rect_column(bar, 1, count, gap), UI_ICON_PLUS,
                   UI_SECONDARY, ID_CLOSER);
    ui_button(rect_column(bar, 2, count, gap), ui_tr(CALC_FIT), UI_SECONDARY,
              ID_FIT);
    ui_button(rect_column(bar, 3, count, gap), ui_tr(CALC_TRACE),
              mode == MODE_TRACE ? UI_PRIMARY : UI_SECONDARY, ID_TRACE);
}

static void graph_draw(void)
{
    static const ui_text_id titles[MODE_COUNT] = {
        CALC_MOVE_GRAPH, CALC_ZOOM_GRAPH, CALC_TRACE_GRAPH,
    };
    static const ui_text_id hints[MODE_COUNT] = {
        CALC_HINT_ZOOM, CALC_HINT_TRACE, CALC_HINT_MOVE,
    };
    struct rect area = ui_screen_area();

    ui_header_action(&area, ui_tr(UI_TOUCH ? CALC_GRAPH : titles[mode]), false,
                     UI_ICON_EDIT, ID_FUNCTIONS);
    ui_key_hint(&area, ui_tr(hints[mode]), NULL);
    if (UI_TOUCH) {
        rect_cut_top(&area, ui_metrics.gap / 2);
        draw_controls(ui_cut_buttons(&area));
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    graph_area = (struct rect){ 0, area.y, LCD_WIDTH, area.h };
    graph_set_size(graph_area.w, graph_area.h);

    struct rect previous = ui_clip(graph_area);
    draw_grid(true);
    draw_grid(false);
    for (int i = 0; i < GRAPH_FUNCTIONS; i++)
        draw_curve(i);
    if (mode == MODE_TRACE)
        draw_trace();
    ui_clip_restore(previous);
}

/* The view has changed: work out what is missing in steps */
static void view_changed(void)
{
    if (graph_work(WORK_COLUMNS))
        ui_set_tick_rate(WORK_HZ);
    ui_redraw_rect(graph_area);
}

static void graph_tick(void)
{
    if (!graph_work(WORK_COLUMNS))
        ui_set_tick_rate(0);
    ui_redraw_rect(graph_area);
}

/* ---- what can be done ---- */

static void next_function(int step)
{
    for (int i = 0; i < GRAPH_FUNCTIONS; i++) {
        trace_function = (trace_function + step + GRAPH_FUNCTIONS) %
                         GRAPH_FUNCTIONS;
        if (state.graph.functions[trace_function][0])
            return;
    }
}

static void set_mode(enum mode new_mode)
{
    static const ui_text_id names[MODE_COUNT] = {
        CALC_MOVE, LANG_ZOOM, CALC_TRACE
    };

    if (mode != new_mode)
        ui_say(ui_tr(names[new_mode]));
    mode = new_mode;
    if (mode != MODE_TRACE)
        return;
    trace_column = graph_area.w / 2;
    if (!state.graph.functions[trace_function][0])
        next_function(1);
}

static void trace_to(int column)
{
    trace_column = MAX(0, MIN(column, graph_area.w - 1));
    ui_redraw_rect(graph_area);
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(CALC_FUNCTIONS), ui_tr(CALC_FIT_HEIGHT), ui_tr(CALC_START_VIEW),
        ui_tr(CALC_LEAVE_GRAPH),
    };

    switch (ui_choose(ui_tr(CALC_GRAPH), entries, ARRAYLEN(entries), -1)) {
    case 0:
        ui_push(&functions_screen);
        break;
    case 1:
        graph_fit();
        break;
    case 2:
        graph_reset_view();
        view_changed();
        break;
    case 3:
        ui_pop();
        break;
    }
}

/* ---- events ---- */

static bool button_pressed(int target)
{
    switch (target) {
    case ID_CLOSER:
        graph_zoom(ZOOM_STEP);
        view_changed();
        return true;
    case ID_FARTHER:
        graph_zoom(1 / ZOOM_STEP);
        view_changed();
        return true;
    case ID_FIT:
        graph_fit();
        return true;
    case ID_TRACE:
        set_mode(mode == MODE_TRACE ? MODE_MOVE : MODE_TRACE);
        return true;
    case ID_FUNCTIONS:
        ui_push(&functions_screen);
        return true;
    default:
        return false;
    }
}

/* `across` and `down` are -1, 0 or 1; a key held goes faster */
static void direction_pressed(int across, int down, int repeat)
{
    int step = repeat > 6 ? 5 : 1;

    switch (mode) {
    case MODE_TRACE:
        if (down)
            next_function(down);
        trace_to(trace_column + across * step);
        break;
    case MODE_ZOOM:
        graph_zoom(across > 0 || down < 0 ? ZOOM_STEP : 1 / ZOOM_STEP);
        view_changed();
        break;
    default:
        graph_move(across * graph_area.w / 16, down * graph_area.h / 16);
        view_changed();
        break;
    }
}

static bool finger_moved(const struct ui_event *event)
{
    if (!rect_contains(graph_area, event->start_x, event->start_y))
        return false;
    if (mode == MODE_TRACE)
        trace_to(event->x - graph_area.x);
    else {
        graph_move(finger_x - event->x, finger_y - event->y);
        view_changed();
    }
    finger_x = event->x;
    finger_y = event->y;
    return true;
}

static bool graph_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_UP:
        direction_pressed(0, -1, event->repeat);
        return true;
    case UI_KEY_DOWN:
        direction_pressed(0, 1, event->repeat);
        return true;
    case UI_KEY_LEFT:
        direction_pressed(-1, 0, event->repeat);
        return true;
    case UI_KEY_RIGHT:
        direction_pressed(1, 0, event->repeat);
        return true;
    case UI_KEY_SELECT:
        set_mode((mode + 1) % MODE_COUNT);
        return true;
    case UI_KEY_SELECT_LONG:
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_ACTIVATE:
        return button_pressed(event->target);
    case UI_TOUCH_DOWN:
        finger_x = event->x;
        finger_y = event->y;
        return false;
    case UI_TOUCH_TAP:
        if (!rect_contains(graph_area, event->x, event->y))
            return false;
        set_mode(MODE_TRACE);
        trace_to(event->x - graph_area.x);
        ui_redraw();                    /* the button too */
        return true;
    case UI_TOUCH_DRAG:
        return finger_moved(event);
    default:
        return false;
    }
}

/* From the tools, or back from the functions, which may have changed */
static void graph_enter(void)
{
    static bool was_told;

    if (!UI_TOUCH && !was_told)         /* Left held moves, unlike elsewhere */
        ui_toast(ui_tr(CALC_HOLD_SELECT));
    was_told = true;
    ui_use_colors(&third_color, 1);
    if (state.graph.units_per_pixel_x == 0)
        graph_reset_view();
    graph_forget();
    set_mode(mode);
    ui_set_tick_rate(WORK_HZ);
}

const struct ui_screen graph_screen = {
    .name = "graph", .enter = graph_enter, .draw = graph_draw,
    .event = graph_event, .tick = graph_tick,
};

/* ---- the list of functions ---- */

static void draw_function_row(struct rect r, int index, bool focused)
{
    const char *function = state.graph.functions[index];
    const char *none = ui_tr(CALC_ADD_FUNCTION);
    int radius = ui_metrics.text / 4, name_width = ui_text_width("y = ");
    int width = function[0] ? expression_width(function)
                            : ui_text_width(none);
    struct rect dot = rect_cut_left(&r, ui_metrics.text);

    (void)focused;
    ui_circle(rect_mid_x(dot), rect_mid_y(dot), radius, curve_color(index));
    rect_cut_left(&r, ui_metrics.gap);
    r = rect_cut_left(&r, name_width + width);
    bool mirrored = ui_mirror_pause();  /* the formula itself */
    ui_text(rect_cut_left(&r, name_width), "y =", ui_colors.text_dim, UI_LEFT);
    if (function[0])
        expression_draw_left(r, function, ui_colors.text);
    else
        ui_text(r, none, ui_colors.text_dim, UI_LEFT);
    ui_mirror_resume(mirrored);
}

static struct ui_list functions_list = {
    .count = GRAPH_FUNCTIONS, .draw_row = draw_function_row,
    .first_id = ID_ROWS,
};

static void functions_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(CALC_FUNCTIONS_OF_X), false);
    ui_key_hint(&area, ui_tr(UI_CHANGE), NULL);
    ui_list(area, &functions_list);
}

static void function_done(const char *tokens, double number)
{
    (void)number;
    rb->strlcpy(state.graph.functions[functions_list.selected], tokens,
                sizeof(state.graph.functions[0]));
}

static bool functions_event(const struct ui_event *event)
{
    static const struct entry_request entry = {
        .title = "y =", .is_function = true, .done = function_done,
    };

    if (event->type != UI_ACTIVATE)
        return ui_list_event(&functions_list, event);
    functions_list.selected = event->target - ID_ROWS;
    entry_open(&entry, state.graph.functions[functions_list.selected]);
    return true;
}

const struct ui_screen functions_screen = {
    .name = "functions", .draw = functions_draw, .event = functions_event,
};
