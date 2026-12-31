/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "chat.h"

int note_scale(int width)
{
    return MAX(width / NOTE_WIDTH, 1);
}

struct rect note_rect(struct rect within)
{
    int scale = MIN(note_scale(within.w), MAX(within.h / NOTE_HEIGHT, 1));

    return rect_centered(within, NOTE_WIDTH * scale, NOTE_HEIGHT * scale);
}

static void draw_row(struct rect row, const struct note *note, int y,
                     int scale, ui_color ink)
{
    int x = 0, length;

    while ((length = note_next_run(note, y, &x)) > 0)
    {
        ui_fill((struct rect) { row.x + x * scale, row.y, length * scale,
                                scale }, ink);
        x += length;
    }
}

void note_draw(struct rect r, const struct note *note, ui_color ink)
{
    int scale = r.w / NOTE_WIDTH;

    for (int y = 0; y < NOTE_HEIGHT; y++)
    {
        struct rect row = { r.x, r.y + y * scale, r.w, scale };
        if (ui_visible(row))
            draw_row(row, note, y, scale, ink);
    }
}
