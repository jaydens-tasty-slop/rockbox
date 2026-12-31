/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "month_grid.h"
#include "calendar.h"
#include "event_row.h"
#include "state.h"
#include "store.h"
#include "texts.h"
#include "plugintexts/calendarapp.h"

#define GRID_DAYS (GRID_WEEKS * 7)
#define MOST_DOTS 3
#define UTF8_BYTES 5                    /* of one letter, with its NUL */

/* ---- which days have events: worked out once for a month ---- */

struct month_marks {
    int first_day;                      /* of the month */
    unsigned version;
    uint8_t days[GRID_DAYS];            /* see store_mark_days() */
};

static int grid_start(int first_day)
{
    int weekday = weekday_of(first_day);

    return first_day - (weekday - settings.first_weekday + 7) % 7;
}

/* A slide shows two months; the third is the one it came from */
static const uint8_t *marks_of(int first_day)
{
    static struct month_marks kept[3];
    static int oldest;
    struct month_marks *marks;

    for (int i = 0; i < 3; i++)
        if (kept[i].version == calendar_version &&
            kept[i].first_day == first_day)
            return kept[i].days;
    marks = &kept[oldest];
    oldest = (oldest + 1) % 3;
    marks->version = calendar_version;
    marks->first_day = first_day;
    store_mark_days(grid_start(first_day), GRID_DAYS, marks->days);
    return marks->days;
}

/* ---- layout ---- */

static int week_number_width(void)
{
    return settings.week_numbers ? ui_text_width("52") + ui_metrics.gap : 0;
}

static struct rect day_cell(struct rect grid, int index)
{
    rect_cut_left(&grid, week_number_width());
    return rect_cell(grid, index % 7, 7, index / 7, GRID_WEEKS, 0);
}

int month_grid_day_at(struct rect r, int first_day, int x, int y)
{
    int day;

    for (int index = 0; index < GRID_DAYS; index++) {
        if (!rect_contains(day_cell(r, index), x, y))
            continue;
        day = grid_start(first_day) + index;
        return day >= FIRST_DAY && day <= LAST_DAY ? day : NO_DAY;
    }
    return NO_DAY;
}

/* ---- drawing ---- */

/* The letter of each weekday stands in one text, Monday first */
static void copy_letter(char letter[UTF8_BYTES], int weekday)
{
    const char *letters = ui_tr(CALENDAR_WEEKDAY_LETTERS);
    int start = rb->utf8seek(letters, weekday);
    int end = rb->utf8seek(letters, weekday + 1);

    rb->strlcpy(letter, letters + start, MIN(end - start + 1, UTF8_BYTES));
}

void weekday_row_draw(struct rect r)
{
    rect_cut_left(&r, week_number_width());
    for (int column = 0; column < 7; column++) {
        int weekday = (settings.first_weekday + column) % 7;
        char letter[UTF8_BYTES];

        copy_letter(letter, weekday);
        ui_text(rect_column(r, column, 7, 0), letter, ui_colors.text_dim,
                UI_CENTER);
    }
}

/* One dot for each calendar; the user's two files are one */
static int dot_colors(ui_color colors[MOST_DOTS], int marks)
{
    const int own = (1 << SOURCE_IMPORTS) - 1;
    int count = 0;

    if (marks & own)
        colors[count++] = source_color(SOURCE_EVENTS);
    for (int source = SOURCE_IMPORTS; source < 8 && count < MOST_DOTS;
         source++)
        if (marks & (1 << source))
            colors[count++] = source_color(source);
    return count;
}

static void draw_dots(struct rect r, int marks, bool is_other_month)
{
    ui_color colors[MOST_DOTS];
    int count = dot_colors(colors, marks);
    int size = UI_SMALL ? 2 : 4, spacing = size + (UI_SMALL ? 1 : 2);
    int x = rect_mid_x(r) - (count * spacing - (spacing - size)) / 2;

    for (int i = 0; i < count; i++, x += spacing) {
        ui_color color = is_other_month
                       ? ui_mix(colors[i], ui_colors.background, 60)
                       : colors[i];
        ui_fill_round((struct rect){ x, r.y, size, size }, size / 2, color);
    }
}

/* A tight screen: the rows are no higher than the numbers, and with
 * a large font lower. Then the numbers are drawn at the height there is. */
#define NUMBERS_ARE_TIGHT (UI_TIGHT || ui_has_large_font())

/* The chosen day is filled, and today a little: there is no room for a ring.
 * If they are the same, the line under the grid says so. Returns the colour
 * for the number. */
static ui_color draw_day_shape(struct rect r, int day)
{
    int radius = UI_SMALL ? 3 : r.h / 2;
    int width = r.h * 4 / 3;

    if (NUMBERS_ARE_TIGHT) {            /* round ends would cut into it */
        radius = 4;
        width = MAX(width, ui_text_width("28") + 8);
    }
    struct rect shape = rect_centered(r, MIN(r.w, width), r.h);

    if (day == chosen_day) {
        ui_fill_round(shape, radius, ui_colors.accent);
        return ui_colors.on_accent;
    }
    if (!now.is_set || day != now.day)
        return ui_colors.text;
    ui_fill_round(shape, radius,
                  ui_mix(ui_colors.accent, ui_colors.background, 75));
    return ui_colors.text;
}

static void draw_day(struct rect cell, int day, int marks, bool is_in_month)
{
    int dots = UI_SMALL ? 2 : 4;
    struct rect dot_row = rect_cut_bottom(&cell, dots + 1);
    ui_color color = ui_mix(ui_colors.text_dim, ui_colors.background, 45);
    char number[4];

    if (!is_in_month && UI_SMALL)
        return;
    if (is_in_month)
        color = draw_day_shape(rect_inset(cell, UI_SMALL ? 1 : 0,
                                          UI_SMALL ? 0 : 1), day);
    rb->snprintf(number, sizeof(number), "%d", date_from_day(day).day);
    if (NUMBERS_ARE_TIGHT && ui_metrics.text >
                             cell.h * (ui_has_large_font() ? 4 : 5) / 4)
        ui_digits(rect_centered(cell, cell.w, cell.h - 4), number, color,
                  UI_CENTER);
    else
        ui_text(cell, number, color, UI_CENTER);
    draw_dots(dot_row, marks, !is_in_month);
}

/* The number is that of the week's Thursday, whatever day weeks begin on */
static void draw_week_number(struct rect grid, int week, int first_day)
{
    struct rect row = rect_row(grid, week, GRID_WEEKS, 0);
    int thursday = first_day + (3 - settings.first_weekday + 7) % 7;
    char number[4];

    rect_cut_bottom(&row, UI_SMALL ? 3 : 5);
    rb->snprintf(number, sizeof(number), "%d", iso_week_of(thursday));
    ui_text(rect_cut_left(&row, week_number_width() - ui_metrics.gap), number,
            ui_mix(ui_colors.accent, ui_colors.background, 35), UI_RIGHT);
}

int month_grid_weeks(int first_day)
{
    int last_day = add_months(first_day, 1) - 1;

    return (last_day - grid_start(first_day)) / 7 + 1;
}

void month_grid_draw(struct rect r, int first_day)
{
    const uint8_t *marks = marks_of(first_day);
    int start = grid_start(first_day);
    int end = add_months(first_day, 1);
    int weeks = settings.week_numbers ? month_grid_weeks(first_day) : 0;

    for (int week = 0; week < weeks; week++)
        draw_week_number(r, week, start + week * 7);
    for (int index = 0; index < GRID_DAYS; index++) {
        int day = start + index;
        struct rect cell = day_cell(r, index);

        if (ui_visible(cell))
            draw_day(cell, day, marks[index], day >= first_day && day < end);
    }
}
