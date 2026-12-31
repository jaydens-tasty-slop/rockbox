/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "faces.h"
#include "clock.h"
#include "calendar.h"
#include "state.h"

/* In the order of their modes: state.face keeps a mode and a look in it */
const struct face faces[FACE_COUNT] = {
    { CLOCK_FACE_MONOLINE, draw_monoline, redraw_monoline },
    { CLOCK_FACE_STACKED, draw_stacked, redraw_stacked },
    { CLOCK_FACE_DIAL, draw_dial, redraw_dial },
    { CLOCK_FACE_FRAME, draw_dial, redraw_dial },
    { CLOCK_FACE_COLUMNS, draw_bit_columns, redraw_bit_columns },
    { CLOCK_FACE_ROWS, draw_bit_rows, redraw_bit_rows },
    { CLOCK_FACE_ROWS_DIGITS, draw_bit_rows, redraw_bit_rows },
};

static const uint8_t first_of_mode[FACE_MODES] = {
    [FACE_DIGITAL] = 0, [FACE_ANALOG] = 2, [FACE_BINARY] = 4,
};

int face_chosen(void)
{
    return first_of_mode[state.face.mode] + state.face.look[state.face.mode];
}

void face_choose(int index)
{
    int mode = FACE_MODES - 1;

    while (index < first_of_mode[mode])
        mode--;
    state.face.mode = mode;
    state.face.look[mode] = index - first_of_mode[mode];
}

struct rect face_below_buttons(struct rect area)
{
    rect_cut_top(&area, ui_metrics.header - area.y);
    return area;
}

void face_draw_date(struct rect r, const struct tm *time)
{
    char date[TIME_TEXT], with_day[UI_DATE_TEXT];

    format_date(date, time);
    if (!date[0])
        return;
    ui_format_weekday_date(with_day, time, date);
    ui_text(r, ui_text_width(with_day) <= r.w ? with_day : date,
            ui_colors.text_dim, UI_CENTER);
}
