/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The faces that show the time in binary: a lit cell is a 1. */
#include "faces.h"
#include "clock.h"
#include "calendar.h"
#include "state.h"

static const ui_text_id unit_letters[3] = {
    CLOCK_LETTER_HOURS, CLOCK_LETTER_MINUTES, CLOCK_LETTER_SECONDS
};

static void draw_bit(struct rect cell, bool is_set)
{
    if (is_set)
        ui_fill_round(cell, cell.w / 4, ui_colors.accent);
    else
        ui_outline_round(cell, cell.w / 4, UI_SMALL ? 1 : 2,
                         ui_colors.outline);
}

/* ---- columns: a column of bits for each decimal digit, HH MM SS ---- */

#define DIGITS     6
#define MOST_BITS  4            /* 9 is 1001 */

static const uint8_t digit_bits[DIGITS] = { 2, 4, 3, 4, 3, 4 };

static void split_digits(const struct tm *time, int digits[DIGITS])
{
    const int units[3] = { time->tm_hour, time->tm_min, time->tm_sec };

    for (int i = 0; i < DIGITS; i++)
        digits[i] = i % 2 ? units[i / 2] % 10 : units[i / 2] / 10;
}

static int bit_gap(void)
{
    return ui_metrics.gap * 3 / 4;
}

/* Both columns of a unit, its letter above them */
static struct rect unit_columns(struct rect area, int unit)
{
    int gap = bit_gap(), unit_gap = 2 * ui_metrics.gap;
    int cell = (area.w - 2 * unit_gap - 3 * gap) / DIGITS;
    int width = DIGITS * cell + 2 * unit_gap + 3 * gap;
    int height = ui_metrics.text + MOST_BITS * (gap + cell);

    area = rect_centered(face_below_buttons(area), width, height);
    return rect_column(area, unit, 3, unit_gap);
}

static struct rect digit_column(struct rect area, int digit)
{
    return rect_column(unit_columns(area, digit / 2), digit % 2, 2,
                       bit_gap());
}

/* The bits stand on the bottom of the column, the lowest one last */
static void draw_digit(struct rect column, int bits, int value)
{
    for (int bit = 0; bit < bits; bit++) {
        draw_bit(rect_cut_bottom(&column, column.w), (value >> bit) & 1);
        rect_cut_bottom(&column, bit_gap());
    }
}

void draw_bit_columns(struct rect area, const struct tm *time)
{
    int digits[DIGITS];

    split_digits(time, digits);
    for (int unit = 0; unit < 3; unit++) {
        struct rect columns = unit_columns(area, unit);
        ui_text(rect_cut_top(&columns, ui_metrics.text),
                ui_tr(unit_letters[unit]),
                ui_colors.text_dim, UI_CENTER);
    }
    for (int i = 0; i < DIGITS; i++)
        draw_digit(digit_column(area, i), digit_bits[i], digits[i]);
}

void redraw_bit_columns(struct rect area, const struct tm *before,
                        const struct tm *now)
{
    int digits_before[DIGITS], digits_now[DIGITS];

    split_digits(before, digits_before);
    split_digits(now, digits_now);
    for (int i = 0; i < DIGITS; i++)
        if (digits_before[i] != digits_now[i])
            ui_redraw_rect(digit_column(area, i));
}

/* ---- rows: a row of six bits for each unit ---- */

#define ROW_BITS 6

/* The heading and the three rows, all of one height */
static struct rect bit_row(struct rect area, int index)
{
    int height = (area.w - ui_metrics.text) / (ROW_BITS + 2);

    area = face_below_buttons(area);
    area = rect_centered(area, area.w, 4 * height + 3 * ui_metrics.gap);
    return rect_row(area, index, 4, ui_metrics.gap);
}

static bool rows_have_digits(void)
{
    return state.face.look[FACE_BINARY] == LOOK_BIT_ROWS_DIGITS;
}

/* The cells of a row lie between its letter and its value in digits */
static struct rect bit_cell(struct rect row, int column)
{
    rect_cut_left(&row, ui_metrics.text);
    if (rows_have_digits())
        rect_cut_right(&row, row.h + ui_metrics.gap);

    struct rect cell = rect_column(row, column, ROW_BITS, bit_gap());
    int size = MIN(cell.w, cell.h);
    return rect_centered(cell, size, size);
}

static void draw_heading(struct rect row)
{
    for (int column = 0; column < ROW_BITS; column++) {
        struct rect cell = bit_cell(row, column);
        char weight[4];

        rb->snprintf(weight, sizeof(weight), "%d",
                     1 << (ROW_BITS - 1 - column));
        cell.y = rect_bottom(row) - cell.h * 5 / 8;
        cell.h = cell.h * 5 / 8;
        ui_digits(cell, weight, ui_colors.text_dim, UI_CENTER);
    }
}

static void draw_unit(struct rect row, int unit, int value)
{
    struct rect letter = row, digits = row;

    letter.w = ui_metrics.text;
    ui_text(letter, ui_tr(unit_letters[unit]), ui_colors.text_dim, UI_LEFT);
    for (int column = 0; column < ROW_BITS; column++)
        draw_bit(bit_cell(row, column),
                 (value >> (ROW_BITS - 1 - column)) & 1);
    if (rows_have_digits()) {
        char text[4];
        rb->snprintf(text, sizeof(text), "%02d", value);
        digits = rect_cut_right(&digits, row.h);
        digits = rect_centered(digits, digits.w,
                               ui_digits_fit(digits.w, row.h * 2 / 3, text));
        ui_digits(digits, text, ui_colors.text, UI_RIGHT);
    }
}

void draw_bit_rows(struct rect area, const struct tm *time)
{
    draw_heading(bit_row(area, 0));
    draw_unit(bit_row(area, 1), 0, time->tm_hour);
    draw_unit(bit_row(area, 2), 1, time->tm_min);
    draw_unit(bit_row(area, 3), 2, time->tm_sec);
}

void redraw_bit_rows(struct rect area, const struct tm *before,
                     const struct tm *now)
{
    if (before->tm_sec != now->tm_sec)
        ui_redraw_rect(bit_row(area, 3));
}
