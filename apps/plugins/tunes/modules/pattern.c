/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pattern moves up as it plays; the row that is heard is in the
 * middle. */
#include "module.h"
#include "../common/player.h"
#include "../common/strip.h"

#define NOTES_IN_OCTAVE 12
#define ROWS_IN_BEAT    4

struct cell { int note, instrument; };  /* from 1; 0: none */

static struct cell read_cell(int position, int row, int channel)
{
    struct cell cell = { 0, 0 };
    int code;

    UniSetRow(UniFindRow(module_track(position, channel), row));
    while ((code = UniGetByte())) {
        if (code == UNI_NOTE)
            cell.note = UniGetByte() + 1;
        else if (code == UNI_INSTRUMENT)
            cell.instrument = UniGetByte() + 1;
        else
            UniSkipOpcode();
    }
    return cell;
}

/* The note, and at the right the instrument if the cell is wide enough */
static void draw_cell(struct rect area, struct cell cell, ui_color note_color,
                      ui_color instrument_color)
{
    static const char names[] = "C-C#D-D#E-F-F#G-G#A-A#B-";
    char text[8];
    struct rect right = { 0, 0, 0, 0 };

    if (area.w > ui_text_width("G#400"))
        right = rect_cut_right(&area, ui_text_width("00"));

    if (cell.note) {
        const char *name = &names[(cell.note - 1) % NOTES_IN_OCTAVE * 2];

        rb->snprintf(text, sizeof(text), "%c%c%d", name[0], name[1],
                     (cell.note - 1) / NOTES_IN_OCTAVE);
        ui_text(area, text, note_color, UI_LEFT);
    } else
        ui_fill((struct rect){ area.x + 2, rect_mid_y(area), area.w / 3, 1 },
                ui_colors.outline);
    if (cell.instrument && right.w) {
        rb->snprintf(text, sizeof(text), "%02d", cell.instrument);
        ui_text(right, text, instrument_color, UI_LEFT);
    }
}

static void draw_row(struct rect line, const struct channel_strip *strip,
                     int position, int row, bool is_heard)
{
    struct rect number = line;
    char text[8];

    number.w = strip->area.x - line.x - 4;
    if (is_heard)
        ui_fill(line, ui_colors.surface_high);
    rb->snprintf(text, sizeof(text), "%d", row);
    ui_text(number, text, is_heard ? ui_colors.accent : row % ROWS_IN_BEAT
                          ? ui_colors.text_dim : ui_colors.text, UI_RIGHT);
    for (int i = strip->first; i < strip->first + strip->visible; i++) {
        struct rect area = rect_column(strip->area, i - strip->first,
                                       strip->visible, 2);
        ui_color note = player_is_muted(i) ? ui_colors.text_dim :
                        is_heard ? ui_colors.text :
                        ui_mix(channel_color(i), ui_colors.text, 45);

        area.y = line.y;
        area.h = line.h;
        draw_cell(rect_inset(area, 1, 0), read_cell(position, row, i), note,
                  player_is_muted(i) ? ui_colors.outline
                                     : ui_colors.text_dim);
    }
}

void pattern_draw(struct rect area, const struct channel_strip *strip,
                  const struct moment *moment)
{
    int height = ui_metrics.text + (UI_SMALL ? 0 : 2);
    int rows = module_rows(moment->position);
    int middle = area.y + (area.h - height) / 2;
    int above = (middle - area.y + height - 1) / height;

    for (int i = -above; i <= above; i++) {
        struct rect line = { area.x, middle + i * height, area.w, height };
        int row = moment->row + i;

        if (row >= 0 && row < rows && ui_visible(line))
            draw_row(line, strip, moment->position, row, i == 0);
    }
}
