/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "graph.h"
#include "maths.h"

/* Floats are precise enough for pixels, and half the size */
struct column {
    float y[GRAPH_FUNCTIONS];
    short row[GRAPH_FUNCTIONS];         /* of y; see rows_known */
    bool known;
    unsigned char defined;              /* a bit for each function */
};

static struct column columns[LCD_WIDTH];
static int width = LCD_WIDTH, height = LCD_HEIGHT;
static int next_unknown;                /* where to look for more work */
static bool rows_known;                 /* false: the view moved up or down */

#define LARGEST_SCALE   1e12
#define SMALLEST_SCALE  1e-12

/* ---- pixels and numbers ---- */

void graph_set_size(int new_width, int new_height)
{
    if (new_width == width && new_height == height)
        return;
    width = MIN(new_width, LCD_WIDTH);
    height = new_height;
    graph_forget();
}

double graph_x(int column)
{
    return state.graph.center_x +
           (column - width / 2) * state.graph.units_per_pixel_x;
}

/* A pixel far outside for what is further out still */
static int clamp_pixel(double pixel)
{
    double farthest = 4 * LCD_HEIGHT;

    return (int)maths_round(pixel < -farthest ? -farthest
                            : pixel > farthest ? farthest : pixel);
}

int graph_column(double x)
{
    return width / 2 + clamp_pixel((x - state.graph.center_x) /
                                   state.graph.units_per_pixel_x);
}

int graph_row(double y)
{
    return height / 2 - clamp_pixel((y - state.graph.center_y) /
                                    state.graph.units_per_pixel_y);
}

double graph_grid_step(double units_per_pixel, int pixels)
{
    double least = units_per_pixel * pixels;
    double power =
        maths_power_of_ten((int)maths_floor(maths_log10(least)));
    double times = least / power;

    return power * (times <= 1 ? 1 : times <= 2 ? 2 : times <= 5 ? 5 : 10);
}

/* ---- values ---- */

bool graph_value_at(int function, double x, double *y)
{
    static struct calc_values values;   /* large for the stack */

    values = state.calculator.values;
    values.degrees = false;
    values.variables[VARIABLE_X] = x;
    struct calc_result result = evaluate(state.graph.functions[function],
                                         &values);
    *y = result.value;
    return result.error == CALC_OK;
}

static void work_out(int index)
{
    struct column *column = &columns[index];
    double x = graph_x(index), y;

    column->known = true;
    column->defined = 0;
    for (int i = 0; i < GRAPH_FUNCTIONS; i++) {
        bool in_range = state.graph.functions[i][0] &&
                        graph_value_at(i, x, &y) && maths_abs(y) < 1e30;
        if (in_range) {
            column->y[i] = (float)y;
            column->row[i] = graph_row(column->y[i]);
            column->defined |= 1 << i;
        }
    }
}

bool graph_value(int function, int column, double *y)
{
    if (column < 0 || column >= width || !columns[column].known ||
        !(columns[column].defined & (1 << function)))
        return false;
    *y = columns[column].y[function];
    return true;
}

static void find_rows(void)
{
    for (int i = 0; i < width * GRAPH_FUNCTIONS; i++) {
        struct column *column = &columns[i / GRAPH_FUNCTIONS];
        int function = i % GRAPH_FUNCTIONS;

        if (column->known && (column->defined & (1 << function)))
            column->row[function] = graph_row(column->y[function]);
    }
    rows_known = true;
}

bool graph_curve_row(int function, int column, int *row)
{
    if (!rows_known)
        find_rows();
    if (!columns[column].known ||
        !(columns[column].defined & (1 << function)))
        return false;
    *row = columns[column].row[function];
    return true;
}

void graph_forget(void)
{
    for (int i = 0; i < LCD_WIDTH; i++)
        columns[i].known = false;
    next_unknown = 0;
}

bool graph_work(int count)
{
    for (; next_unknown < width; next_unknown++) {
        if (columns[next_unknown].known)
            continue;
        if (count-- == 0)
            return true;
        work_out(next_unknown);
    }
    return false;
}

/* ---- moving ---- */

void graph_move(int by_columns, int by_rows)
{
    int kept = MAX(width - abs(by_columns), 0);

    state.graph.center_x += by_columns * state.graph.units_per_pixel_x;
    state.graph.center_y -= by_rows * state.graph.units_per_pixel_y;
    if (by_rows != 0)
        rows_known = false;
    if (by_columns == 0)
        return;

    if (by_columns > 0)
        rb->memmove(columns, columns + width - kept,
                    kept * sizeof(columns[0]));
    else
        rb->memmove(columns + width - kept, columns,
                    kept * sizeof(columns[0]));
    int first_new = by_columns > 0 ? kept : 0;
    for (int i = first_new; i < first_new + width - kept; i++)
        columns[i].known = false;
    next_unknown = 0;
}

void graph_zoom(double factor)
{
    double x = state.graph.units_per_pixel_x / factor;
    double y = state.graph.units_per_pixel_y / factor;

    if (MIN(x, y) < SMALLEST_SCALE || MAX(x, y) > LARGEST_SCALE)
        return;
    state.graph.units_per_pixel_x = x;
    state.graph.units_per_pixel_y = y;
    graph_forget();
}

void graph_fit(void)
{
    double lowest = 0, highest = 0, y;
    bool any = false;

    graph_work(width);
    for (int i = 0; i < width * GRAPH_FUNCTIONS; i++) {
        if (!graph_value(i % GRAPH_FUNCTIONS, i / GRAPH_FUNCTIONS, &y))
            continue;
        lowest = any ? MIN(lowest, y) : y;
        highest = any ? MAX(highest, y) : y;
        any = true;
    }
    if (!any)
        return;
    state.graph.center_y = (lowest + highest) / 2;
    rows_known = false;
    /* a tenth of the height stays free; a level line keeps its scale */
    double scale = (highest - lowest) / (height * 9 / 10);
    if (scale > SMALLEST_SCALE && scale < LARGEST_SCALE)
        state.graph.units_per_pixel_y = scale;
}

void graph_reset_view(void)
{
    state.graph.center_x = state.graph.center_y = 0;
    state.graph.units_per_pixel_x = state.graph.units_per_pixel_y =
        20.0 / LCD_WIDTH;
    graph_forget();
}
