/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "icon_bar.h"

#define LARGEST_PICTURE 20

static const struct ui_stroke undo_strokes[] = {
    { 14, 34, 60, 34 }, { 14, 34, 34, 14 }, { 14, 34, 34, 54 },
    { 60, 34, 78, 42 }, { 78, 42, 84, 58 }, { 84, 58, 78, 74 },
    { 78, 74, 60, 82 }, { 60, 82, 34, 82 },
};
static const struct ui_stroke redo_strokes[] = {
    { 86, 34, 40, 34 }, { 86, 34, 66, 14 }, { 86, 34, 66, 54 },
    { 40, 34, 22, 42 }, { 22, 42, 16, 58 }, { 16, 58, 22, 74 },
    { 22, 74, 40, 82 }, { 40, 82, 66, 82 },
};
static const struct ui_stroke erase_strokes[] = {
    { 6, 50, 32, 18 }, { 32, 18, 94, 18 }, { 94, 18, 94, 82 },
    { 94, 82, 32, 82 }, { 32, 82, 6, 50 }, { 48, 36, 76, 64 },
    { 76, 36, 48, 64 },
};
static const struct ui_stroke flag_strokes[] = {
    { 30, 10, 30, 92 }, { 30, 12, 80, 30 }, { 80, 30, 30, 50 },
};
/* One arrow each way */
static const struct ui_stroke other_way_strokes[] = {
    { 12, 32, 88, 32 }, { 88, 32, 70, 14 }, { 88, 32, 70, 50 },
    { 88, 70, 12, 70 }, { 12, 70, 30, 52 }, { 12, 70, 30, 88 },
};
/* A square with a mark in it */
static const struct ui_stroke mark_strokes[] = {
    { 14, 14, 86, 14 }, { 86, 14, 86, 86 }, { 86, 86, 14, 86 },
    { 14, 86, 14, 14 }, { 38, 38, 62, 62 }, { 62, 38, 38, 62 },
};

#define STROKES(name) { UI_ICON_NONE, name, ARRAYLEN(name) }

const struct picture picture_back = { UI_ICON_BACK, NULL, 0 };
const struct picture picture_menu = { UI_ICON_MORE, NULL, 0 };
const struct picture picture_pencil = { UI_ICON_EDIT, NULL, 0 };
const struct picture picture_magnify = { UI_ICON_SEARCH, NULL, 0 };
const struct picture picture_lock = { UI_ICON_LOCK, NULL, 0 };
const struct picture picture_undo = STROKES(undo_strokes);
const struct picture picture_redo = STROKES(redo_strokes);
const struct picture picture_erase = STROKES(erase_strokes);
const struct picture picture_flag = STROKES(flag_strokes);
const struct picture picture_mark = STROKES(mark_strokes);
const struct picture picture_other_way = STROKES(other_way_strokes);

#if UI_SPEECH
static const struct picture_words {
    const struct picture *picture;
    const char *name;
    bool is_switch;
} picture_words[] = {
    { &picture_back, "Back", false }, { &picture_menu, "Menu", false },
    { &picture_undo, "Undo", false }, { &picture_redo, "Redo", false },
    { &picture_erase, "Delete", false }, { &picture_pencil, "Pencil", true },
    { &picture_magnify, "Zoom", true }, { &picture_flag, "Flag", true },
    { &picture_lock, "Lock", true }, { &picture_mark, "Mark", true },
    { &picture_other_way, "Direction", true },
};

static const struct picture_words *words_of(const struct picture *picture)
{
    const struct picture_words *words = picture_words;

    while (words->picture != picture)
        words++;
    return words;
}

const char *picture_name(const struct picture *picture)
{
    return words_of(picture)->name;
}

static void say_button(struct rect r, const struct bar_button *button)
{
    ui_spoken(r, picture_name(button->picture));
    if (words_of(button->picture)->is_switch)
        ui_spoken_state(r, button->on);
}
#else
#define say_button(r, button) ((void)0)
#endif

static void draw_button(struct rect r, const struct bar_button *button)
{
    const struct picture *picture = button->picture;
    int size = MIN(LARGEST_PICTURE, MIN(r.w, r.h) - 4);
    struct rect middle = rect_centered(r, size, size);
    struct rect field = rect_inset(r, MIN(r.w / 16, 2), MIN(r.h / 12, 3));
    bool chosen = ui_is_pressed(button->id) || ui_is_focused(button->id);
    ui_color color = button->on ? ui_colors.on_accent
                   : button->idle ? ui_colors.outline : ui_colors.text;

    ui_target(r, button->id);
    if (ui_is_read()) {
        say_button(r, button);
        return;
    }
    if (button->on)
        ui_fill_round(field, field.h / 4, ui_colors.accent);
    else if (chosen)
        ui_fill_round(field, field.h / 4, ui_colors.surface_high);
    if (chosen)
        ui_outline_round(field, field.h / 4, 1, ui_colors.text);
    if (picture->strokes)
        ui_strokes(middle, picture->strokes, picture->count,
                   size >= 16 ? 2 : 1, color);
    else
        ui_icon(middle, picture->icon, color);
}

void icon_bar(struct rect r, const struct bar_button *buttons, int count)
{
    for (int i = 0; i < count; i++)
        draw_button(rect_column(r, i, count, 0), &buttons[i]);
}
