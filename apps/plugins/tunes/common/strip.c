/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "strip.h"
#include "player.h"

static struct channel_strip strip;
static int channel_count;
static int dragged_from;        /* `first` when the finger landed, or -1 */

ui_color channel_color(int channel)
{
    /* clear on light and on dark; neighbours differ in more than hue */
    static const ui_color colors[] = {
        0x3b8ee8, 0xe8743b, 0x2fa866, 0xc65bcf, 0xc99a1b, 0x18a3b0,
        0xe0506e, 0x7a78ea, 0x86a62a, 0xb8733d, 0x4c9fd6, 0xd16aa5,
    };

    return colors[channel % ARRAYLEN(colors)];
}

static int clamp_first(int first)
{
    return ui_clamp(first, 0, channel_count - strip.visible);
}

void strip_to_start(void)
{
    strip.first = 0;
    dragged_from = -1;
}

struct channel_strip strip_place(const struct format *format, struct rect area,
                                 int touch_height)
{
    int width = ui_text_width(format->cell_sample) + 5;

    if (format->indent_sample)
        rect_cut_left(&area, ui_text_width(format->indent_sample) + 4);
    channel_count = player_song()->channels;
    strip.area = area;
    strip.touch_height = touch_height;
    strip.visible = ui_clamp(area.w / width, 1, channel_count);
    strip.first = clamp_first(strip.first);
    return strip;
}

struct rect strip_cell(const struct channel_strip *place, int channel)
{
    return rect_column(place->area, channel - place->first, place->visible, 2);
}

/* The mark has some air in it, which the name may use */
static int mark_room(void)
{
    return ui_metrics.text / 5;
}

static int mark_size(void)
{
    return ui_metrics.text / 2;
}

/* Where the name goes: beside the mark for more channels, if there is one */
static struct rect name_place(const struct channel_strip *place, int channel,
                              struct rect cell)
{
    cell = rect_inset(cell, 1, 0);
    if (channel == place->first && channel > 0)
        rect_cut_left(&cell, mark_room());
    if (channel == place->first + place->visible - 1 &&
        channel < channel_count - 1)
        rect_cut_right(&cell, mark_room());
    return cell;
}

/* The level rises from the bottom, behind the name */
static void draw_cell(const struct format *format,
                      const struct channel_strip *place,
                      int channel, int level, int id)
{
    char name[32];
    struct rect cell = strip_cell(place, channel);
    bool is_muted = player_is_muted(channel);
    ui_color color = channel_color(channel);
    struct rect bar = rect_cut_bottom(&cell, 3), filled = cell;

    ui_fill(cell, ui_is_pressed(id) ? ui_colors.surface_high
                                    : ui_colors.surface);
    ui_fill(bar, is_muted ? ui_colors.outline : color);
    if (!is_muted) {
        filled = rect_cut_bottom(&filled, cell.h * level / FULL_LEVEL);
        ui_fill(filled, ui_mix(ui_colors.surface, color, 55));
    }
    ui_spoken_state(cell, !is_muted);
    if (is_muted && format->muted_says_off && !ui_is_read())
        rb->strlcpy(name, ui_tr(TUNES_CELL_OFF), sizeof(name));
    else
        format->channel_name(channel, name, sizeof(name));
    ui_text(name_place(place, channel, cell), name,
            is_muted ? ui_colors.negative : ui_colors.text, UI_CENTER);
    if (ui_is_focused(id))
        ui_outline_round(rect_union(cell, bar), 2, 2, ui_colors.accent);
}

/* Marks at the ends, where there are more channels */
static void draw_more_marks(const struct channel_strip *place)
{
    int size = mark_size();
    struct rect left = rect_centered(place->area, place->area.w, size);
    struct rect right = left;

    if (place->first > 0)
        ui_icon(rect_cut_left(&left, size), UI_ICON_BACK, ui_colors.text);
    if (place->first + place->visible < channel_count)
        ui_icon(rect_cut_right(&right, size), UI_ICON_FORWARD,
                ui_colors.text);
}

void strip_draw(const struct format *format, const struct channel_strip *place,
                const struct moment *moment, int first_id)
{
    for (int i = place->first; i < place->first + place->visible; i++) {
        struct rect cell = strip_cell(place, i), touch = cell;

        touch.h = place->touch_height;
        ui_target(touch, first_id + i);
        if (ui_visible(cell))
            draw_cell(format, place, i, moment->levels[i], first_id + i);
    }
    draw_more_marks(place);
}

/* ---- to the channels that don't fit ---- */

bool strip_owns_drag(int x, int y)
{
    struct rect touch = strip.area;

    touch.h = strip.touch_height;
    return channel_count > strip.visible && rect_contains(touch, x, y);
}

static bool step_by_key(int direction, int first_id)
{
    int channel = ui_focus() - first_id;
    int edge = direction < 0 ? strip.first : strip.first + strip.visible - 1;
    int next = channel + direction;

    if (channel != edge || !ui_is_focused(ui_focus()) ||
        next < 0 || next >= channel_count)
        return false;
    strip.first = clamp_first(strip.first + direction);
    ui_set_focus(first_id + next);
    ui_redraw();                        /* all of them moved */
    return true;
}

bool strip_event(const struct ui_event *event, int first_id)
{
    switch (event->type) {
    case UI_KEY_LEFT:
        return step_by_key(-1, first_id);
    case UI_KEY_RIGHT:
        return step_by_key(1, first_id);
    case UI_TOUCH_DOWN:
        dragged_from = strip_owns_drag(event->x, event->y) ? strip.first : -1;
        return false;
    case UI_TOUCH_DRAG:
        if (dragged_from < 0)
            return false;
        strip.first = clamp_first(dragged_from + (event->start_x - event->x) *
                                  strip.visible / strip.area.w);
        return true;
    default:
        return false;
    }
}
